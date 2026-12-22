"""Pure-Python core logic for the HehkuBus integration.

This module intentionally has zero Home Assistant imports so that it can be
unit tested with plain ``pytest`` on Python 3.9+.
"""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from datetime import datetime, time, timedelta
from typing import Any, Dict, Optional, Tuple

from .const import (
    CMD_NONE,
    CMD_OTA,
    CMD_START,
    CMD_STOP,
    DEFAULT_DEPARTURE_TIME,
    DEFAULT_DURATION_MIN,
    DEFAULT_OTA_CHANNEL,
    DEFAULT_POLL_INTERVAL_MIN,
    DEVICE_ID_REGEX,
    MAX_DURATION_MIN,
    MAX_POLL_INTERVAL_MIN,
    MAX_SLEEP_SEC,
    MIN_DURATION_MIN,
    MIN_POLL_INTERVAL_MIN,
    MIN_SLEEP_SEC,
    OTA_CHANNELS,
    PRE_START_WAKE_LEAD_SEC,
    STATE_HEATING,
    STATE_IDLE,
)

_DEVICE_ID_RE = re.compile(DEVICE_ID_REGEX)


def validate_device_id(value: str) -> str:
    """Return a validated device id or raise ``ValueError``."""
    if not isinstance(value, str):
        raise ValueError("device_id must be a string")
    cleaned = value.strip()
    if not cleaned:
        raise ValueError("device_id must not be empty")
    if not _DEVICE_ID_RE.match(cleaned):
        raise ValueError(
            "device_id may only contain lowercase letters, digits and underscores"
        )
    return cleaned


def parse_departure_time(value: str) -> time:
    """Parse ``'HH:MM'`` or ``'HH:MM:SS'`` into a :class:`datetime.time`."""
    if not isinstance(value, str):
        raise ValueError("departure time must be a string")
    cleaned = value.strip()
    if not cleaned:
        raise ValueError("departure time must not be empty")
    parts = cleaned.split(":")
    if len(parts) == 2:
        hour, minute, second = parts[0], parts[1], "0"
    elif len(parts) == 3:
        hour, minute, second = parts
    else:
        raise ValueError("departure time must be 'HH:MM' or 'HH:MM:SS'")
    try:
        return time(int(hour), int(minute), int(second))
    except (TypeError, ValueError) as err:
        raise ValueError(f"invalid departure time: {value!r}") from err


def next_departure_dt(departure: time, now: datetime) -> datetime:
    """Return the next departure datetime relative to ``now``."""
    base = now.replace(
        hour=departure.hour,
        minute=departure.minute,
        second=departure.second,
        microsecond=0,
    )
    if base <= now:
        base = base + timedelta(days=1)
    return base


def clamp_int(val: int, lo: int, hi: int) -> int:
    """Clamp ``val`` into the inclusive range ``[lo, hi]``."""
    try:
        num = int(val)
    except (TypeError, ValueError) as err:
        raise ValueError(f"value must be an integer: {val!r}") from err
    if lo > hi:
        lo, hi = hi, lo
    return max(lo, min(hi, num))


def compute_sleep_sec(
    schedule_enabled: bool,
    duration_min: int,
    poll_interval_min: int,
    departure: time,
    now: datetime,
) -> int:
    """Compute how long the device may sleep before the next wake-up."""
    max_sleep = clamp_int(int(poll_interval_min) * 60, MIN_SLEEP_SEC, MAX_SLEEP_SEC)
    if not schedule_enabled:
        return max_sleep
    dep = next_departure_dt(departure, now)
    dur_sec = clamp_int(
        int(duration_min), MIN_DURATION_MIN, MAX_DURATION_MIN
    ) * 60
    sec_to_start = int(
        (dep - now).total_seconds() - dur_sec - PRE_START_WAKE_LEAD_SEC
    )
    return clamp_int(sec_to_start, MIN_SLEEP_SEC, max_sleep)


def compute_command(
    manual_heat: bool,
    schedule_enabled: bool,
    duration_min: int,
    departure: time,
    ota_update: bool,
    is_heating: bool,
    now: datetime,
) -> str:
    """Decide which command should be sent to the heater."""
    dur = clamp_int(int(duration_min), MIN_DURATION_MIN, MAX_DURATION_MIN)
    dep = next_departure_dt(departure, now)
    mins_to_start = ((dep - now).total_seconds() / 60.0) - dur

    if manual_heat:
        return CMD_START
    if schedule_enabled and mins_to_start <= 3.0 and mins_to_start >= -float(dur):
        return CMD_START
    if is_heating:
        return CMD_STOP
    if ota_update:
        return CMD_OTA
    return CMD_NONE


def _as_float(value: Any) -> Optional[float]:
    if value is None or isinstance(value, bool):
        return None
    try:
        return float(value)
    except (TypeError, ValueError):
        return None


def _as_int(value: Any) -> Optional[int]:
    if value is None or isinstance(value, bool):
        return None
    try:
        return int(value)
    except (TypeError, ValueError):
        return None


def _as_bool(value: Any) -> bool:
    if isinstance(value, str):
        return value.strip().lower() in ("1", "true", "yes", "on", "heating")
    return bool(value)


def _as_str(value: Any) -> Optional[str]:
    if value is None:
        return None
    text = str(value).strip()
    return text or None


def parse_telemetry_payload(payload: dict, now_iso: str) -> dict:
    """Normalize an incoming telemetry payload."""
    if not isinstance(payload, dict):
        raise ValueError("telemetry payload must be a dict")
    return {
        "battery_v": _as_float(payload.get("battery_v")),
        "coolant_c": _as_float(payload.get("coolant_c")),
        "flame": _as_bool(payload.get("flame", False)),
        "heating": _as_bool(payload.get("heating", False)),
        "op_state": _as_int(payload.get("op_state")),
        "rssi": _as_int(payload.get("rssi")),
        "net": _as_str(payload.get("net")),
        "wake": _as_str(payload.get("wake")),
        "fw": _as_str(payload.get("fw")),
        "last_seen": now_iso,
    }


def build_config_json_snippet(device_id: str, webhook_id: str) -> dict:
    """Build a configuration snippet matching the ESP32 HehkuBus-Setup /import handler."""
    return {
        "device_id": device_id,
        "ha_webhook": webhook_id,
        "command_entity": f"sensor.{device_id}_command",
        "webhook_path": f"/api/webhook/{webhook_id}",
    }


@dataclass
class DeviceState:
    """Runtime state of a single HehkuBus device."""

    battery_v: Optional[float] = None
    coolant_c: Optional[float] = None
    flame: bool = False
    heating: bool = False
    op_state: Optional[int] = None
    rssi: Optional[int] = None
    net: Optional[str] = None
    wake: Optional[str] = None
    fw: Optional[str] = None
    last_seen: Optional[str] = None
    has_telemetry: bool = False

    heat: bool = False
    schedule_enabled: bool = False
    duration_min: int = DEFAULT_DURATION_MIN
    poll_interval_min: int = DEFAULT_POLL_INTERVAL_MIN
    departure_time: time = field(
        default_factory=lambda: parse_departure_time(DEFAULT_DEPARTURE_TIME)
    )
    ota_channel: str = DEFAULT_OTA_CHANNEL
    ota_update: bool = False

    def apply_telemetry(self, payload: dict, now_iso: str) -> dict:
        """Apply a telemetry payload and report state transitions."""
        data = parse_telemetry_payload(payload, now_iso)
        previous_heating = bool(self.heating)

        self.battery_v = data["battery_v"]
        self.coolant_c = data["coolant_c"]
        self.flame = data["flame"]
        self.heating = data["heating"]
        self.op_state = data["op_state"]
        self.rssi = data["rssi"]
        self.net = data["net"]
        self.wake = data["wake"]
        self.fw = data["fw"]
        self.last_seen = data["last_seen"]
        self.has_telemetry = True

        heating_started = False
        heating_stopped = False

        if self.heating:
            if not previous_heating:
                self.heat = True
                heating_started = True
        elif previous_heating and not self.heating:
            self.heat = False
            self.schedule_enabled = False
            heating_stopped = True

        return {
            "heating_started": bool(heating_started),
            "heating_stopped": bool(heating_stopped),
            "schedule_ota_reset": bool(self.ota_update),
        }

    def heater_state(self) -> str:
        """Return the human readable heater state."""
        return STATE_HEATING if self.heating else STATE_IDLE

    def get_command_state_and_attrs(
        self, now: datetime
    ) -> Tuple[str, Dict[str, Any]]:
        """Return the current command and its attribute dictionary."""
        cmd = compute_command(
            manual_heat=self.heat,
            schedule_enabled=self.schedule_enabled,
            duration_min=self.duration_min,
            departure=self.departure_time,
            ota_update=self.ota_update,
            is_heating=self.heating,
            now=now,
        )
        sleep_sec = compute_sleep_sec(
            schedule_enabled=self.schedule_enabled,
            duration_min=self.duration_min,
            poll_interval_min=self.poll_interval_min,
            departure=self.departure_time,
            now=now,
        )
        attrs = {
            "cmd": cmd,
            "duration": self.duration_min,
            "sleep_sec": sleep_sec,
            "ota_channel": self.ota_channel,
            "last_seen": self.last_seen,
            "rssi": self.rssi,
            "net": self.net,
            "fw": self.fw,
        }
        return cmd, attrs

    def get_webasto_attrs(self) -> dict:
        """Return the full telemetry attribute dictionary."""
        return {
            "battery_v": self.battery_v,
            "coolant_c": self.coolant_c,
            "flame": self.flame,
            "heating": self.heating,
            "op_state": self.op_state,
            "rssi": self.rssi,
            "net": self.net,
            "wake": self.wake,
            "fw": self.fw,
            "last_seen": self.last_seen,
        }

    def set_duration(self, minutes: int) -> int:
        """Set the heating duration in minutes (clamped)."""
        self.duration_min = clamp_int(
            minutes, MIN_DURATION_MIN, MAX_DURATION_MIN
        )
        return self.duration_min

    def set_poll_interval(self, minutes: int) -> int:
        """Set the poll interval in minutes (clamped)."""
        self.poll_interval_min = clamp_int(
            minutes, MIN_POLL_INTERVAL_MIN, MAX_POLL_INTERVAL_MIN
        )
        return self.poll_interval_min

    def set_ota_channel(self, channel: str) -> str:
        """Set the OTA channel, validating against the known channels."""
        if not isinstance(channel, str):
            raise ValueError("ota channel must be a string")
        cleaned = channel.strip().lower()
        if cleaned not in OTA_CHANNELS:
            raise ValueError(
                f"invalid ota channel: {channel!r} (expected one of {OTA_CHANNELS})"
            )
        self.ota_channel = cleaned
        return self.ota_channel
