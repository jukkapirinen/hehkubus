"""Unit tests for the HehkuBus HACS Home Assistant custom integration."""

from __future__ import annotations

import json
import re
import sys
import types
from datetime import datetime, time, timedelta, timezone
from pathlib import Path
from unittest.mock import MagicMock

import pytest

REPO_ROOT = Path(__file__).resolve().parents[1]
PKG_DIR = REPO_ROOT / "custom_components" / "hehkubus"

# Register lightweight namespace package entries so importing .const/.core does
# not execute __init__.py (which requires homeassistant at runtime).
if "custom_components" not in sys.modules:
    _cc = types.ModuleType("custom_components")
    _cc.__path__ = [str(REPO_ROOT / "custom_components")]  # type: ignore[attr-defined]
    sys.modules["custom_components"] = _cc
if "custom_components.hehkubus" not in sys.modules:
    _pkg = types.ModuleType("custom_components.hehkubus")
    _pkg.__path__ = [str(PKG_DIR)]  # type: ignore[attr-defined]
    sys.modules["custom_components.hehkubus"] = _pkg

from custom_components.hehkubus import const, core  # noqa: E402

TZ = timezone(timedelta(hours=2))


# ---------------------------------------------------------------------------
# Metadata checks
# ---------------------------------------------------------------------------


def test_hacs_and_manifest_metadata() -> None:
    hacs = json.loads((REPO_ROOT / "hacs.json").read_text(encoding="utf-8"))
    assert hacs["name"] == "HehkuBus"
    assert hacs["render_readme"] is True

    manifest = json.loads(
        (REPO_ROOT / "custom_components" / "hehkubus" / "manifest.json").read_text(
            encoding="utf-8"
        )
    )
    assert manifest["domain"] == "hehkubus"
    assert manifest["config_flow"] is True
    assert "webhook" in manifest["dependencies"]

    version_str = (REPO_ROOT / "VERSION").read_text(encoding="utf-8").strip()
    assert re.fullmatch(r"\d+\.\d+\.\d+", version_str)
    assert manifest["version"] == version_str


# ---------------------------------------------------------------------------
# Validation & time helpers
# ---------------------------------------------------------------------------


@pytest.mark.parametrize("slug", ["hehkubus", "vw_caddy_1", "a", "device_0"])
def test_validate_device_id_valid(slug: str) -> None:
    assert core.validate_device_id(slug) == slug
    assert core.validate_device_id(f"  {slug}  ") == slug


@pytest.mark.parametrize("bad", ["", "   ", "HehkuBus", "hehku-bus", "a b", "a.b"])
def test_validate_device_id_invalid(bad: str) -> None:
    with pytest.raises(ValueError):
        core.validate_device_id(bad)


def test_parse_departure_time() -> None:
    assert core.parse_departure_time("07:30") == time(7, 30, 0)
    assert core.parse_departure_time("06:15:30") == time(6, 15, 30)
    with pytest.raises(ValueError):
        core.parse_departure_time("25:00")
    with pytest.raises(ValueError):
        core.parse_departure_time("bad")


def test_next_departure_dt() -> None:
    now = datetime(2026, 1, 10, 6, 0, 0, tzinfo=TZ)
    same_day = core.next_departure_dt(time(7, 30), now)
    assert same_day == datetime(2026, 1, 10, 7, 30, 0, tzinfo=TZ)
    assert same_day.tzinfo == TZ

    next_day = core.next_departure_dt(time(5, 0), now)
    assert next_day == datetime(2026, 1, 11, 5, 0, 0, tzinfo=TZ)

    exact = core.next_departure_dt(time(6, 0), now)
    assert exact == datetime(2026, 1, 11, 6, 0, 0, tzinfo=TZ)


# ---------------------------------------------------------------------------
# sleep_sec & command state machine
# ---------------------------------------------------------------------------


def test_compute_sleep_sec_schedule_disabled() -> None:
    now = datetime(2026, 1, 10, 5, 0, 0, tzinfo=TZ)
    assert core.compute_sleep_sec(False, 30, 60, time(7, 30), now) == 3600
    assert core.compute_sleep_sec(False, 30, 120, time(7, 30), now) == 7200
    assert core.compute_sleep_sec(False, 30, 1, time(7, 30), now) == 60


def test_compute_sleep_sec_schedule_enabled() -> None:
    # Departure 07:30, duration 30 min -> start 07:00, wake lead 3 min -> 06:57
    far = datetime(2026, 1, 10, 4, 0, 0, tzinfo=TZ)
    assert core.compute_sleep_sec(True, 30, 60, time(7, 30), far) == 3600

    within = datetime(2026, 1, 10, 6, 40, 0, tzinfo=TZ)
    # 07:00 - 06:40 = 1200s; minus 180s lead = 1020s
    assert core.compute_sleep_sec(True, 30, 60, time(7, 30), within) == 1020

    very_close = datetime(2026, 1, 10, 6, 59, 0, tzinfo=TZ)
    assert core.compute_sleep_sec(True, 30, 60, time(7, 30), very_close) == 60


def test_compute_command_priorities() -> None:
    dep = time(7, 30)
    outside = datetime(2026, 1, 10, 5, 0, 0, tzinfo=TZ)
    inside = datetime(2026, 1, 10, 6, 58, 0, tzinfo=TZ)  # 2 min before 07:00 start

    # Manual heat always wins
    assert (
        core.compute_command(True, False, 30, dep, True, False, outside)
        == const.CMD_START
    )
    # Schedule window starts heater
    assert (
        core.compute_command(False, True, 30, dep, False, False, inside)
        == const.CMD_START
    )
    # Schedule outside window stays none (or stop if heating)
    assert (
        core.compute_command(False, True, 30, dep, False, False, outside)
        == const.CMD_NONE
    )
    assert (
        core.compute_command(False, True, 30, dep, False, True, outside)
        == const.CMD_STOP
    )
    # Heating with manual off -> stop (beats OTA)
    assert (
        core.compute_command(False, False, 30, dep, True, True, outside)
        == const.CMD_STOP
    )
    # Idle with OTA enabled -> ota
    assert (
        core.compute_command(False, False, 30, dep, True, False, outside)
        == const.CMD_OTA
    )
    # Idle with everything off -> none
    assert (
        core.compute_command(False, False, 30, dep, False, False, outside)
        == const.CMD_NONE
    )


# ---------------------------------------------------------------------------
# Telemetry parsing & DeviceState transitions
# ---------------------------------------------------------------------------


def test_parse_telemetry_payload() -> None:
    payload = {
        "battery_v": 12.45,
        "coolant_c": 42,
        "flame": True,
        "heating": True,
        "op_state": 2,
        "rssi": -57,
        "net": "wifi",
        "wake": "timer",
        "fw": "main-a1b2c3d",
    }
    parsed = core.parse_telemetry_payload(payload, "2026-01-10T06:00:00+02:00")
    assert parsed["battery_v"] == 12.45
    assert parsed["coolant_c"] == 42.0
    assert parsed["flame"] is True
    assert parsed["heating"] is True
    assert parsed["op_state"] == 2
    assert parsed["rssi"] == -57
    assert parsed["net"] == "wifi"
    assert parsed["wake"] == "timer"
    assert parsed["fw"] == "main-a1b2c3d"
    assert parsed["last_seen"] == "2026-01-10T06:00:00+02:00"

    asleep = core.parse_telemetry_payload(
        {"battery_v": 12.6, "coolant_c": None, "flame": False, "heating": False},
        "2026-01-10T06:05:00+02:00",
    )
    assert asleep["coolant_c"] is None

    with pytest.raises(ValueError):
        core.parse_telemetry_payload("not-a-dict", "2026-01-10T06:05:00+02:00")  # type: ignore[arg-type]


def test_device_state_heat_sync_and_oneshot_schedule_reset() -> None:
    state = core.DeviceState()
    state.schedule_enabled = True

    # Idle webhook while already idle must NOT reset schedule_enabled
    res0 = state.apply_telemetry(
        {"battery_v": 12.5, "coolant_c": None, "flame": False, "heating": False},
        "2026-01-10T06:00:00+02:00",
    )
    assert state.schedule_enabled is True
    assert res0["heating_started"] is False
    assert res0["heating_stopped"] is False

    # Heating starts -> auto-sync heat ON
    res1 = state.apply_telemetry(
        {"battery_v": 12.2, "coolant_c": 35, "flame": True, "heating": True},
        "2026-01-10T07:00:00+02:00",
    )
    assert state.heat is True
    assert state.heater_state() == const.STATE_HEATING
    assert res1["heating_started"] is True
    assert res1["heating_stopped"] is False

    # Heating transitions true -> false -> reset BOTH heat and schedule_enabled
    res2 = state.apply_telemetry(
        {"battery_v": 12.6, "coolant_c": 60, "flame": False, "heating": False},
        "2026-01-10T07:30:00+02:00",
    )
    assert state.heat is False
    assert state.schedule_enabled is False
    assert state.heater_state() == const.STATE_IDLE
    assert res2["heating_stopped"] is True


def test_turn_heat_off_while_heating_survives_next_webhook() -> None:
    """Regression test: user turning Heat OFF while heating must yield 'stop'."""
    state = core.DeviceState()
    state.apply_telemetry(
        {"battery_v": 12.2, "coolant_c": 40, "flame": True, "heating": True},
        "2026-01-10T07:00:00+02:00",
    )
    assert state.heat is True
    assert state.heating is True

    # User toggles switch.<device_id>_heat OFF while heater is still burning
    state.heat = False

    # Next 60s ESP32 check-in still reports heating: true
    state.apply_telemetry(
        {"battery_v": 12.2, "coolant_c": 45, "flame": True, "heating": True},
        "2026-01-10T07:01:00+02:00",
    )
    assert state.heat is False
    now = datetime(2026, 1, 10, 7, 1, 0, tzinfo=TZ)
    cmd, _attrs = state.get_command_state_and_attrs(now)
    assert cmd == const.CMD_STOP


def test_device_state_command_attrs_and_controls() -> None:
    state = core.DeviceState()
    state.set_duration(120)
    assert state.duration_min == 60
    state.set_poll_interval(5)
    assert state.poll_interval_min == 10
    state.set_ota_channel("test")
    assert state.ota_channel == "test"
    with pytest.raises(ValueError):
        state.set_ota_channel("nightly")

    state.apply_telemetry(
        {
            "battery_v": 12.4,
            "coolant_c": 20,
            "flame": False,
            "heating": False,
            "rssi": -61,
            "net": "wifi",
            "fw": "test-1234567",
        },
        "2026-01-10T05:00:00+02:00",
    )
    now = datetime(2026, 1, 10, 5, 0, 0, tzinfo=TZ)
    cmd, attrs = state.get_command_state_and_attrs(now)
    assert cmd == const.CMD_NONE
    assert set(attrs.keys()) == {
        "cmd",
        "duration",
        "sleep_sec",
        "ota_channel",
        "last_seen",
        "rssi",
        "net",
        "fw",
    }
    assert attrs["cmd"] == cmd
    assert attrs["duration"] == 60
    assert attrs["sleep_sec"] == 600
    assert attrs["ota_channel"] == "test"
    assert attrs["fw"] == "test-1234567"


def test_build_config_json_snippet() -> None:
    snippet = core.build_config_json_snippet("vw_caddy", "wh_test_placeholder")
    assert snippet == {
        "device_id": "vw_caddy",
        "ha_webhook": "wh_test_placeholder",
        "command_entity": "sensor.vw_caddy_command",
        "webhook_path": "/api/webhook/wh_test_placeholder",
    }


def test_multi_device_state_isolation() -> None:
    caddy = core.DeviceState()
    transporter = core.DeviceState()

    caddy.heat = True
    caddy.ota_update = True
    caddy.set_ota_channel("test")
    caddy.apply_telemetry({"heating": True, "fw": "test-111"}, "2026-01-10T05:00:00+02:00")

    assert transporter.heat is False
    assert transporter.ota_update is False
    assert transporter.ota_channel == "main"
    assert transporter.heating is False
    assert transporter.fw is None


# ---------------------------------------------------------------------------
# Coordinator 15s OTA auto-reset & multi-device isolation (stubbed HA)
# ---------------------------------------------------------------------------


def _load_coordinator_with_ha_stub(monkeypatch: pytest.MonkeyPatch):
    scheduled: list[tuple[float, object, MagicMock]] = []

    def fake_call_later(_hass, delay, action):
        cancel = MagicMock()
        scheduled.append((delay, action, cancel))
        return cancel

    # Minimal aiohttp.web stub
    aiohttp_mod = types.ModuleType("aiohttp")

    class FakeContentTypeError(Exception):
        pass

    aiohttp_mod.ContentTypeError = FakeContentTypeError
    web_mod = types.ModuleType("aiohttp.web")
    web_mod.Request = object
    web_mod.Response = object
    web_mod.json_response = lambda data, status=200: types.SimpleNamespace(
        data=data, status=status
    )
    aiohttp_mod.web = web_mod

    # Minimal homeassistant stubs
    ha_mod = types.ModuleType("homeassistant")
    ha_components = types.ModuleType("homeassistant.components")
    ha_webhook = types.ModuleType("homeassistant.components.webhook")
    ha_webhook.async_register = MagicMock()
    ha_webhook.async_unregister = MagicMock()
    ha_components.webhook = ha_webhook

    ha_config_entries = types.ModuleType("homeassistant.config_entries")
    ha_config_entries.ConfigEntry = object

    ha_core = types.ModuleType("homeassistant.core")
    ha_core.HomeAssistant = object
    ha_core.callback = lambda fn: fn

    ha_helpers = types.ModuleType("homeassistant.helpers")
    ha_dr = types.ModuleType("homeassistant.helpers.device_registry")
    ha_dr.DeviceInfo = dict
    ha_helpers.device_registry = ha_dr

    ha_dispatcher = types.ModuleType("homeassistant.helpers.dispatcher")
    ha_dispatcher.async_dispatcher_send = MagicMock()

    ha_event = types.ModuleType("homeassistant.helpers.event")
    ha_event.async_call_later = fake_call_later
    ha_event.async_track_time_interval = lambda _hass, _cb, _interval: MagicMock()

    ha_util = types.ModuleType("homeassistant.util")
    ha_dt = types.ModuleType("homeassistant.util.dt")
    ha_dt.now = lambda: datetime(2026, 1, 10, 5, 0, 0, tzinfo=TZ)
    ha_util.dt = ha_dt

    modules = {
        "aiohttp": aiohttp_mod,
        "aiohttp.web": web_mod,
        "homeassistant": ha_mod,
        "homeassistant.components": ha_components,
        "homeassistant.components.webhook": ha_webhook,
        "homeassistant.config_entries": ha_config_entries,
        "homeassistant.core": ha_core,
        "homeassistant.helpers": ha_helpers,
        "homeassistant.helpers.device_registry": ha_dr,
        "homeassistant.helpers.dispatcher": ha_dispatcher,
        "homeassistant.helpers.event": ha_event,
        "homeassistant.util": ha_util,
        "homeassistant.util.dt": ha_dt,
    }
    for name, mod in modules.items():
        monkeypatch.setitem(sys.modules, name, mod)

    sys.modules.pop("custom_components.hehkubus.coordinator", None)
    import importlib

    coord_mod = importlib.import_module("custom_components.hehkubus.coordinator")
    return coord_mod.HehkuBusCoordinator, scheduled


def _fake_entry(entry_id: str, device_name: str, device_id: str, webhook_id: str):
    return types.SimpleNamespace(
        entry_id=entry_id,
        title=device_name,
        data={
            "device_name": device_name,
            "device_id": device_id,
            "webhook_id": webhook_id,
        },
        options={},
    )


def test_coordinator_15s_ota_reset_and_isolation(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    import asyncio

    HehkuBusCoordinator, scheduled = _load_coordinator_with_ha_stub(monkeypatch)
    hass = MagicMock()

    c_a = HehkuBusCoordinator(
        hass, _fake_entry("e1", "VW Caddy", "caddy_a", "wh_placeholder_a")
    )
    c_b = HehkuBusCoordinator(
        hass, _fake_entry("e2", "Transporter", "transporter_b", "wh_placeholder_b")
    )

    assert c_a.signal_update != c_b.signal_update
    assert c_a.webhook_id != c_b.webhook_id

    c_a.set_ota_update(True)
    assert c_a.get_command_state_and_attrs()[0] == const.CMD_OTA
    assert c_b.get_command_state_and_attrs()[0] == const.CMD_NONE

    class FakeRequest:
        async def json(self):
            return {"battery_v": 12.5, "coolant_c": None, "flame": False, "heating": False}

    # First webhook schedules 15s delayed reset while keeping command == "ota"
    resp = asyncio.run(c_a.async_handle_webhook(hass, c_a.webhook_id, FakeRequest()))
    assert resp.status == 200
    assert len(scheduled) == 1
    delay1, cb1, cancel1 = scheduled[0]
    assert delay1 == const.OTA_RESET_DELAY_SEC == 15
    assert c_a.state.ota_update is True
    assert c_a.get_command_state_and_attrs()[0] == const.CMD_OTA

    # Re-triggering webhook cancels prior timer and schedules a fresh 15s timer
    asyncio.run(c_a.async_handle_webhook(hass, c_a.webhook_id, FakeRequest()))
    cancel1.assert_called_once()
    assert len(scheduled) == 2
    delay2, cb2, _cancel2 = scheduled[1]
    assert delay2 == 15

    # Firing the callback after 15s resets OTA switch OFF -> command becomes "none"
    cb2(datetime(2026, 1, 10, 5, 0, 15, tzinfo=TZ))
    assert c_a.state.ota_update is False
    assert c_a.get_command_state_and_attrs()[0] == const.CMD_NONE


def test_webhook_rejects_bad_content_type_and_non_dict(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    import asyncio

    HehkuBusCoordinator, _scheduled = _load_coordinator_with_ha_stub(monkeypatch)
    hass = MagicMock()
    coord = HehkuBusCoordinator(
        hass, _fake_entry("e1", "VW Caddy", "caddy_a", "wh_placeholder_a")
    )

    class BadContentTypeRequest:
        async def json(self):
            raise sys.modules["aiohttp"].ContentTypeError("not json")

    class NonDictRequest:
        async def json(self):
            return ["unexpected"]

    r1 = asyncio.run(coord.async_handle_webhook(hass, coord.webhook_id, BadContentTypeRequest()))
    assert r1.status == 400
    r2 = asyncio.run(coord.async_handle_webhook(hass, coord.webhook_id, NonDictRequest()))
    assert r2.status == 400


def test_operating_state_and_fault_code_labels() -> None:
    assert core.operating_state_name(None) is None
    assert core.operating_state_name(0x04) == "Off"
    assert core.operating_state_name(0x06) == "Combustion (full load)"
    assert core.operating_state_name(0x11) == "Flame detector measuring"
    assert core.operating_state_name(0x1A) == "Cooling"
    assert core.operating_state_name(0x20) == "Control idle period"
    assert core.operating_state_name(0x21) == "Soft start"
    assert core.operating_state_name(0x2E) == "Glowing"
    assert core.operating_state_name(0xFE) == "Unknown (0xFE)"

    assert core.fault_code_name(None, None) is None
    assert core.fault_code_name(0, 0) == "OK"
    assert core.fault_code_name(0x02, 1) == "No start"
    assert core.fault_code_name(0x07, 1) == "Heating unit interlocked"
    assert core.fault_code_name(0x12, 1) == "W-Bus communication failure"
    assert core.fault_code_name(0x84, 1) == "Operating voltage too low"
    assert core.fault_code_name(0x55, 1) == "Fault 0x55"

    # Multi-error summary formatting & deduplication
    assert core.fault_codes_summary([], 0, 0) == "OK"
    assert (
        core.fault_codes_summary([0x12, 0x84, 0x12], 0x12, 3)
        == "W-Bus communication failure; Operating voltage too low"
    )

    state = core.DeviceState()
    state.apply_telemetry(
        {"heating": False, "op_state": 4, "err_code": 0, "err_count": 0},
        "2026-12-22T18:30:00+02:00",
    )
    attrs = state.get_webasto_attrs()
    assert attrs["op_state_name"] == "Off"
    assert attrs["err_name"] == "OK"
    assert attrs["err_codes"] == []

    # Multiple errors from new firmware
    state.apply_telemetry(
        {
            "heating": False,
            "op_state": 4,
            "err_code": 0x12,
            "err_count": 2,
            "err_codes": [0x12, 0x84],
        },
        "2026-12-23T13:30:00+02:00",
    )
    attrs = state.get_webasto_attrs()
    assert attrs["err_codes"] == [0x12, 0x84]
    assert (
        attrs["err_name"]
        == "W-Bus communication failure; Operating voltage too low"
    )

    # Backward compatibility with older firmware (only err_code + err_count)
    state.apply_telemetry(
        {"heating": False, "op_state": 4, "err_code": 0x12, "err_count": 1},
        "2026-12-23T13:31:00+02:00",
    )
    attrs = state.get_webasto_attrs()
    assert attrs["err_codes"] == [0x12]
    assert attrs["err_name"] == "W-Bus communication failure"
    assert attrs["err_count"] == 1

    # Ignore RF remote fault (0x12 / VCDS 02245) option: shows OK alone, surfaces other faults
    ignored_state = core.DeviceState(ignore_rf_remote_fault=True)
    ignored_state.apply_telemetry(
        {"heating": False, "op_state": 4, "err_code": 0x12, "err_count": 1},
        "2026-12-23T14:40:00+02:00",
    )
    assert ignored_state.get_webasto_attrs()["err_name"] == "OK"

    ignored_state.apply_telemetry(
        {
            "heating": False,
            "op_state": 4,
            "err_code": 0x12,
            "err_count": 2,
            "err_codes": [0x12, 0x84],
        },
        "2026-12-23T14:41:00+02:00",
    )
    assert (
        ignored_state.get_webasto_attrs()["err_name"]
        == "Operating voltage too low"
    )
