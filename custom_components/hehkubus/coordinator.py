"""Coordinator for the HehkuBus integration."""

from __future__ import annotations

from datetime import timedelta
import logging
from typing import TYPE_CHECKING, Any, Callable

import aiohttp
from aiohttp import web

from homeassistant.components import webhook
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant, callback
from homeassistant.helpers import device_registry as dr
from homeassistant.helpers.dispatcher import async_dispatcher_send
from homeassistant.helpers.event import async_call_later, async_track_time_interval
from homeassistant.util import dt as dt_util

from .const import (
    CONF_IGNORE_RF_REMOTE_FAULT,
    DOMAIN,
    MAX_DURATION_MIN,
    MAX_POLL_INTERVAL_MIN,
    MIN_DURATION_MIN,
    MIN_POLL_INTERVAL_MIN,
    OTA_RESET_DELAY_SEC,
    SIGNAL_UPDATE_PREFIX,
)
from .core import DeviceState, build_config_json_snippet, validate_device_id

if TYPE_CHECKING:  # pragma: no cover
    from datetime import time as time_cls

_LOGGER = logging.getLogger(__name__)


class HehkuBusCoordinator:
    """Coordinate a single HehkuBus (Webasto ESP32-C3) device."""

    def __init__(self, hass: HomeAssistant, entry: ConfigEntry) -> None:
        """Initialize the coordinator."""
        self.hass = hass
        self.entry = entry

        data = {**entry.data, **entry.options}

        self.device_name: str = str(
            data.get("device_name") or entry.title or "HehkuBus"
        ).strip()
        self.device_id: str = validate_device_id(
            str(data.get("device_id") or "").strip()
        )
        self.webhook_id: str = str(data.get("webhook_id") or "").strip()
        self.ignore_rf_remote_fault: bool = bool(
            data.get(CONF_IGNORE_RF_REMOTE_FAULT, False)
        )

        self.state = DeviceState(
            ignore_rf_remote_fault=self.ignore_rf_remote_fault
        )

        self.signal_update = f"{SIGNAL_UPDATE_PREFIX}{self.device_id}"

        self._ota_reset_unsub: Callable[[], None] | None = None
        self._schedule_tick_unsub: Callable[[], None] | None = None
        self._webhook_registered: bool = False

    @property
    def device_info(self) -> dr.DeviceInfo:
        """Return info to identify the device."""
        return dr.DeviceInfo(
            identifiers={(DOMAIN, self.device_id)},
            name=self.device_name,
            manufacturer="jukkapirinen",
            model="Webasto Thermo Top V",
        )

    @callback
    def async_notify(self) -> None:
        """Signal listeners that the device state changed."""
        async_dispatcher_send(self.hass, self.signal_update)

    def snapshot(self) -> dict[str, Any]:
        """Return a plain dict snapshot of the current state."""
        return {
            "device_id": self.device_id,
            "device_name": self.device_name,
            "webhook_id": self.webhook_id,
            "telemetry": {
                "battery_v": self.state.battery_v,
                "coolant_c": self.state.coolant_c,
                "flame": self.state.flame,
                "heating": self.state.heating,
                "op_state": self.state.op_state,
                "rssi": self.state.rssi,
                "net": self.state.net,
                "wake": self.state.wake,
                "fw": self.state.fw,
                "last_seen": self.state.last_seen,
                "has_telemetry": self.state.has_telemetry,
            },
            "controls": {
                "heat": self.state.heat,
                "schedule_enabled": self.state.schedule_enabled,
                "duration_min": self.state.duration_min,
                "poll_interval_min": self.state.poll_interval_min,
                "departure_time": self.state.departure_time,
                "ota_channel": self.state.ota_channel,
                "ota_update": self.state.ota_update,
            },
            "heater_state": self.state.heater_state(),
        }

    def get_config_snippet(self) -> dict:
        """Return the ready-to-import hehkubus-config.json snippet."""
        return build_config_json_snippet(self.device_id, self.webhook_id)

    def get_command_state_and_attrs(self) -> tuple[str, dict]:
        """Return the command state and its attributes."""
        return self.state.get_command_state_and_attrs(dt_util.now())

    def get_webasto_attrs(self) -> dict:
        """Return the Webasto attribute mapping."""
        return self.state.get_webasto_attrs()

    def get_heater_state(self) -> str:
        """Return the current heater state string."""
        return self.state.heater_state()

    @callback
    def async_register_webhook(self) -> None:
        """Register the telemetry webhook for this device."""
        if self._webhook_registered:
            return

        webhook.async_register(
            self.hass,
            DOMAIN,
            f"{self.device_name} ({self.device_id})",
            self.webhook_id,
            self.async_handle_webhook,
            allowed_methods=["POST"],
            local_only=False,
        )
        self._webhook_registered = True

    @callback
    def async_unregister_webhook(self) -> None:
        """Unregister the telemetry webhook for this device."""
        if not self._webhook_registered:
            return
        self._webhook_registered = False
        webhook.async_unregister(self.hass, self.webhook_id)

    @callback
    def async_cancel_timers(self) -> None:
        """Cancel any pending timers owned by this coordinator."""
        if self._ota_reset_unsub is not None:
            self._ota_reset_unsub()
            self._ota_reset_unsub = None
        if self._schedule_tick_unsub is not None:
            self._schedule_tick_unsub()
            self._schedule_tick_unsub = None

    @callback
    def _sync_schedule_ticker(self) -> None:
        """Ensure the 1-minute ticker runs only while the schedule is enabled."""
        if self.state.schedule_enabled:
            if self._schedule_tick_unsub is None:
                self._schedule_tick_unsub = async_track_time_interval(
                    self.hass, self._async_schedule_tick, timedelta(minutes=1)
                )
        elif self._schedule_tick_unsub is not None:
            self._schedule_tick_unsub()
            self._schedule_tick_unsub = None

    @callback
    def _async_schedule_tick(self, _now: Any = None) -> None:
        """Refresh entities so sensor.<device_id>_command updates with time."""
        self.async_notify()

    @callback
    def schedule_ota_reset(self, delay_sec: float = OTA_RESET_DELAY_SEC) -> None:
        """Schedule the automatic clearing of the OTA update flag."""
        if self._ota_reset_unsub is not None:
            self._ota_reset_unsub()
            self._ota_reset_unsub = None
        self._ota_reset_unsub = async_call_later(
            self.hass, delay_sec, self._async_reset_ota
        )

    @callback
    def _async_reset_ota(self, _now: Any = None) -> None:
        """Clear the OTA update flag once the device had its chance."""
        self._ota_reset_unsub = None
        if self.state.ota_update:
            self.state.ota_update = False
            self.async_notify()

    async def async_handle_webhook(
        self, hass: HomeAssistant, webhook_id: str, request: web.Request
    ) -> web.Response:
        """Handle an incoming telemetry payload."""
        try:
            payload = await request.json()
        except (ValueError, TypeError, UnicodeDecodeError, aiohttp.ContentTypeError):
            return web.json_response(
                {"ok": False, "error": "invalid_json"}, status=400
            )

        if not isinstance(payload, dict):
            return web.json_response(
                {"ok": False, "error": "invalid_payload"}, status=400
            )

        result = self.state.apply_telemetry(payload, dt_util.now().isoformat())

        if result.get("heating_stopped"):
            self._sync_schedule_ticker()

        if result.get("schedule_ota_reset"):
            self.schedule_ota_reset(OTA_RESET_DELAY_SEC)

        self.async_notify()

        return web.json_response({"ok": True, "device_id": self.device_id})

    @callback
    def set_heat(self, enabled: bool) -> None:
        """Turn heating on or off."""
        self.state.heat = bool(enabled)
        self.async_notify()

    @callback
    def set_schedule_enabled(self, enabled: bool) -> None:
        """Enable or disable the pre-heat schedule."""
        self.state.schedule_enabled = bool(enabled)
        self._sync_schedule_ticker()
        self.async_notify()

    @callback
    def set_ota_update(self, enabled: bool) -> None:
        """Request (or cancel) an OTA update."""
        self.state.ota_update = bool(enabled)
        if not self.state.ota_update and self._ota_reset_unsub is not None:
            self._ota_reset_unsub()
            self._ota_reset_unsub = None
        self.async_notify()

    @callback
    def set_duration(self, minutes: int) -> None:
        """Set the heating duration in minutes."""
        minutes = max(MIN_DURATION_MIN, min(MAX_DURATION_MIN, int(minutes)))
        self.state.set_duration(minutes)
        self.async_notify()

    @callback
    def set_poll_interval(self, minutes: int) -> None:
        """Set the telemetry poll interval in minutes."""
        minutes = max(MIN_POLL_INTERVAL_MIN, min(MAX_POLL_INTERVAL_MIN, int(minutes)))
        self.state.set_poll_interval(minutes)
        self.async_notify()

    @callback
    def set_departure_time(self, value: time_cls) -> None:
        """Set the desired departure time."""
        self.state.departure_time = value
        self.async_notify()

    @callback
    def set_ota_channel(self, channel: str) -> None:
        """Set the OTA channel."""
        self.state.set_ota_channel(channel)
        self.async_notify()
