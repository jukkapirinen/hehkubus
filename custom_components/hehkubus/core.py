"""Pure-Python core logic for the HehkuBus integration.

This module intentionally has zero Home Assistant imports so that it can be
unit tested with plain ``pytest`` on Python 3.9+.
"""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from datetime import datetime, time, timedelta
from typing import Any, Dict, Iterable, List, Optional, Tuple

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
    WBUS_FAULT_RF_REMOTE_COMM,
)

_DEVICE_ID_RE = re.compile(DEVICE_ID_REGEX)

WBUS_OP_STATE_NAMES: Dict[int, str] = {
    0x00: "Burn out",
    0x01: "Deactivation",
    0x02: "Burn out ADR",
    0x03: "Burn out ramp",
    0x04: "Off",
    0x05: "Combustion (part load)",
    0x06: "Combustion (full load)",
    0x07: "Fuel supply",
    0x08: "Combustion air fan start",
    0x09: "Fuel supply interruption",
    0x0A: "Diagnostic state",
    0x0B: "Fuel pump interruption",
    0x0C: "EMF measurement",
    0x0D: "Debounce",
    0x0E: "Deactivation",
    0x0F: "Flame detector interrogation",
    0x10: "Flame detector cooling",
    0x11: "Flame detector measuring",
    0x12: "Flame detector measuring (ZUE)",
    0x13: "Fan start-up",
    0x14: "Glow plug ramp",
    0x15: "Heater interlock",
    0x16: "Initialization",
    0x17: "Fuel bubble compensation",
    0x18: "Fan cold start-up",
    0x19: "Cold start enrichment",
    0x1A: "Cooling",
    0x1B: "Load change (PL -> FL)",
    0x1C: "Ventilation",
    0x1D: "Load change (FL -> PL)",
    0x1E: "New initialization",
    0x1F: "Controlled operation",
    0x20: "Control idle period",
    0x21: "Soft start",
    0x22: "Safety time",
    0x23: "Purge",
    0x24: "Start",
    0x25: "Stabilization",
    0x26: "Start ramp",
    0x27: "Out of power",
    0x28: "Interlock",
    0x29: "Interlock ADR",
    0x2A: "Stabilization time",
    0x2B: "Change to controlled operation",
    0x2C: "Decision state",
    0x2D: "Prestart fuel supply",
    0x2E: "Glowing",
    0x2F: "Glowing power control",
    0x30: "Delay lowering",
    0x31: "Sluggish fan start",
    0x32: "Additional glowing",
    0x33: "Ignition interruption",
    0x34: "Ignition",
    0x35: "Intermittent glowing",
    0x36: "Application monitoring",
    0x37: "Interlock save to memory",
    0x38: "Heater interlock deactivation",
    0x39: "Output control",
    0x3A: "Circulating pump control",
    0x3B: "Initialization uP",
    0x3C: "Stray light interrogation",
    0x3D: "Prestart",
    0x3E: "Pre-ignition",
    0x3F: "Flame ignition",
    0x40: "Flame stabilization",
    0x41: "Combustion (parking heat)",
    0x42: "Combustion (suppl. heat)",
    0x43: "Combustion failure (parking heat)",
    0x44: "Combustion failure (suppl. heat)",
    0x45: "Heater off after-run",
    0x46: "Control idle after-run",
    0x47: "After-run due to failure",
    0x48: "Timed after-run due to failure",
    0x49: "Interlock circulation pump",
    0x4A: "Control idle after parking heat",
    0x4B: "Control idle after suppl. heat",
    0x4C: "Control idle (suppl. heat + pump)",
    0x4D: "Circulation pump only",
    0x4E: "Waiting loop overvoltage",
    0x4F: "Fault memory update",
    0x50: "Waiting loop",
    0x51: "Component test",
    0x52: "Boost",
    0x53: "Cooling",
    0x54: "Heater interlock permanent",
    0x55: "Fan idle",
    0x56: "Break away",
    0x57: "Temperature interrogation",
    0x58: "Prestart undervoltage",
    0x59: "Accident interrogation",
    0x5A: "After-run solenoid valve",
    0x5B: "Fault memory update (solenoid)",
    0x5C: "Timed after-run (solenoid)",
    0x5D: "Startup attempt",
    0x5E: "Prestart extension",
    0x5F: "Combustion process",
    0x60: "Timed after-run (undervoltage)",
    0x61: "Fault memory update (switch-off)",
    0x62: "Ramp full load",
}

# Official Webasto W-Bus / Webasto Thermo Test fault code table (command 0x56 0x01).
WBUS_FAULT_CODE_NAMES: Dict[int, str] = {
    0x00: "OK",
    0x01: "Defective control unit",
    0x02: "No start",
    0x03: "Flame failure",
    0x04: "Supply voltage too high",
    0x05: "Flame detected prior to combustion",
    0x06: "Heating unit overheated",
    0x07: "Heating unit interlocked",
    0x08: "Metering pump short circuit",
    0x09: "Combustion air fan short circuit",
    0x0A: "Glow plug / flame monitor short circuit",
    0x0B: "Circulation pump short circuit",
    0x0C: "No communication to air condition",
    0x0D: "Green LED short circuit",
    0x0E: "Yellow LED short circuit",
    0x0F: "No configuration signal",
    0x10: "Solenoid valve short circuit",
    0x11: "ECU wrong coded",
    0x12: "W-Bus communication failure",
    0x13: "Vehicle fan relay short circuit",
    0x14: "Temperature sensor short circuit",
    0x15: "Combustion air fan blocked",
    0x16: "Battery main switch short circuit",
    0x17: "Invalid air flow reduction",
    0x18: "Customer-specific bus comm failure",
    0x81: "EOL checksum error",
    0x82: "No start during test-run",
    0x83: "Flame failure",
    0x84: "Operating voltage too low",
    0x85: "Flame detected after combustion",
    0x87: "Heater lock-out permanent",
    0x88: "Metering pump interruption",
    0x89: "Combustion air fan interruption",
    0x8A: "Glow plug / flame monitor interruption",
    0x8B: "Circulation pump interruption",
    0x8C: "Electronic fuel pump fault",
    0x91: "Control unit locked / neutral coded",
    0x92: "Command refresh failure",
}


def operating_state_name(op_state: Optional[int]) -> Optional[str]:
    """Return a human-readable Webasto W-Bus operating state label."""
    if op_state is None:
        return None
    code = int(op_state)
    return WBUS_OP_STATE_NAMES.get(code, f"Unknown (0x{code:02X})")


def fault_code_name(
    err_code: Optional[int], err_count: Optional[int] = None
) -> Optional[str]:
    """Return a human-readable Webasto W-Bus fault code label."""
    if err_code is None and err_count is None:
        return None
    if (err_count is not None and int(err_count) == 0) or (
        err_code is not None and int(err_code) == 0
    ):
        return "OK"
    if err_code is None:
        return f"Fault ({int(err_count)} stored)"
    code = int(err_code)
    return WBUS_FAULT_CODE_NAMES.get(code, f"Fault 0x{code:02X}")


def fault_codes_summary(
    err_codes: Optional[List[int]],
    err_code: Optional[int] = None,
    err_count: Optional[int] = None,
    ignored_codes: Optional[Iterable[int]] = None,
) -> Optional[str]:
    """Return a human-readable summary for one or more stored W-Bus faults."""
    ignored = {int(c) for c in ignored_codes} if ignored_codes else set()
    codes: List[int] = []
    if err_codes:
        for c in err_codes:
            ci = _as_int(c)
            if ci is not None and ci > 0 and ci not in codes:
                codes.append(ci)
    elif err_code is not None and int(err_code) > 0:
        codes.append(int(err_code))

    if codes:
        visible = [c for c in codes if c not in ignored]
        if not visible:
            return "OK"
        labels = [WBUS_FAULT_CODE_NAMES.get(c, f"Fault 0x{c:02X}") for c in visible]
        text = "; ".join(labels)
        if len(text) > 255:
            text = text[:252] + "..."
        return text

    return fault_code_name(err_code, err_count)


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


def _as_int_list(value: Any) -> Optional[List[int]]:
    if not isinstance(value, list):
        return None
    out: List[int] = []
    for item in value:
        iv = _as_int(item)
        if iv is not None:
            out.append(iv)
    return out


def parse_telemetry_payload(payload: dict, now_iso: str) -> dict:
    """Normalize an incoming telemetry payload."""
    if not isinstance(payload, dict):
        raise ValueError("telemetry payload must be a dict")
    err_code = _as_int(payload.get("err_code"))
    err_count = _as_int(payload.get("err_count"))
    err_codes = _as_int_list(payload.get("err_codes"))
    if err_codes is None:
        if err_code is not None and err_code > 0:
            err_codes = [err_code]
        elif err_count is not None or err_code is not None:
            err_codes = []
    return {
        "battery_v": _as_float(payload.get("battery_v")),
        "coolant_c": _as_float(payload.get("coolant_c")),
        "flame": _as_bool(payload.get("flame", False)),
        "heating": _as_bool(payload.get("heating", False)),
        "op_state": _as_int(payload.get("op_state")),
        "err_code": err_code,
        "err_count": err_count,
        "err_codes": err_codes,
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
    err_code: Optional[int] = None
    err_count: Optional[int] = None
    err_codes: Optional[List[int]] = None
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
    ignore_rf_remote_fault: bool = False

    def apply_telemetry(self, payload: dict, now_iso: str) -> dict:
        """Apply a telemetry payload and report state transitions."""
        data = parse_telemetry_payload(payload, now_iso)
        previous_heating = bool(self.heating)

        self.battery_v = data["battery_v"]
        self.coolant_c = data["coolant_c"]
        self.flame = data["flame"]
        self.heating = data["heating"]
        self.op_state = data["op_state"]
        self.err_code = data["err_code"]
        self.err_count = data["err_count"]
        self.err_codes = data["err_codes"]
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
            "op_state_name": operating_state_name(self.op_state),
            "err_code": self.err_code,
            "err_count": self.err_count,
            "err_codes": self.err_codes,
            "err_name": fault_codes_summary(
                self.err_codes,
                self.err_code,
                self.err_count,
                ignored_codes=(
                    {WBUS_FAULT_RF_REMOTE_COMM}
                    if self.ignore_rf_remote_fault
                    else None
                ),
            ),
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
