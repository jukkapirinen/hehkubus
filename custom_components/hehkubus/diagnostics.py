"""Diagnostics support for the HehkuBus integration."""

from __future__ import annotations

from typing import Any

from homeassistant.components.diagnostics import async_redact_data
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant

from .const import DOMAIN
from .coordinator import HehkuBusCoordinator

TO_REDACT = {"webhook_id", "webhook_path", "ha_webhook"}


def _get_coordinator(hass: HomeAssistant, entry: ConfigEntry) -> HehkuBusCoordinator | None:
    """Return the coordinator for *entry*, if loaded."""
    data = hass.data.get(DOMAIN) or {}
    coordinator = data.get(entry.entry_id)
    return coordinator if isinstance(coordinator, HehkuBusCoordinator) else None


async def async_get_config_entry_diagnostics(
    hass: HomeAssistant, entry: ConfigEntry
) -> dict[str, Any]:
    """Return diagnostics for a config entry."""
    data = {**entry.data, **entry.options}

    device_id = str(data.get("device_id") or "")
    device_name = str(data.get("device_name") or entry.title or "")
    webhook_id = str(data.get("webhook_id") or "")

    coordinator = _get_coordinator(hass, entry)

    if coordinator is not None:
        device_id = coordinator.device_id
        device_name = coordinator.device_name
        webhook_id = coordinator.webhook_id
        hehkubus_config_json = coordinator.get_config_snippet()

        command_state, command_attrs = coordinator.get_command_state_and_attrs()
        snapshot = coordinator.snapshot()

        return async_redact_data(
            {
                "device_id": device_id,
                "device_name": device_name,
                "webhook_id": webhook_id,
                "hehkubus_config_json": hehkubus_config_json,
                "webasto_state": snapshot["telemetry"],
                "heater_state": snapshot["heater_state"],
                "command_state": command_state,
                "command_attrs": command_attrs,
                "controls": snapshot["controls"],
            },
            TO_REDACT,
        )

    return async_redact_data(
        {
            "device_id": device_id,
            "device_name": device_name,
            "webhook_id": webhook_id,
            "hehkubus_config_json": None,
            "webasto_state": None,
            "heater_state": None,
            "command_state": None,
            "command_attrs": None,
            "controls": None,
        },
        TO_REDACT,
    )
