"""Sensors for the HehkuBus integration."""

from __future__ import annotations

from datetime import datetime
import logging
from typing import Any

from homeassistant.components.sensor import (
    SensorDeviceClass,
    SensorEntity,
    SensorStateClass,
)
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback
from homeassistant.util import dt as dt_util

from .const import DOMAIN, WBUS_FAULT_RF_REMOTE_COMM, STATE_IDLE
from .core import fault_code_name, fault_codes_summary, operating_state_name
from .entity import HehkuBusEntity

_LOGGER = logging.getLogger(__name__)


async def async_setup_entry(
    hass: HomeAssistant,
    entry: ConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    """Set up the HehkuBus sensor platform for a config entry."""
    coordinator = hass.data[DOMAIN][entry.entry_id]

    entities: list[HehkuBusEntity] = [
        HehkuBusWebastoSensor(coordinator),
        HehkuBusOperatingStateSensor(coordinator),
        HehkuBusFaultSensor(coordinator),
        HehkuBusCommandSensor(coordinator),
        HehkuBusBatteryVoltageSensor(coordinator),
        HehkuBusCoolantTemperatureSensor(coordinator),
        HehkuBusRssiSensor(coordinator),
        HehkuBusFirmwareSensor(coordinator),
        HehkuBusLastSeenSensor(coordinator),
    ]

    async_add_entities(entities)


class HehkuBusWebastoSensor(HehkuBusEntity, SensorEntity):
    """Report the Webasto heater state."""

    _attr_icon = "mdi:fire"
    _attr_native_unit_of_measurement = None

    def __init__(self, coordinator) -> None:
        """Initialize the sensor."""
        super().__init__(coordinator)
        suffix = "webasto"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Webasto"
        self.entity_id = f"sensor.{coordinator.device_id}_{suffix}"

    @property
    def native_value(self) -> str:
        """Return the heater state."""
        try:
            return self.coordinator.state.heater_state()
        except Exception:  # pragma: no cover - defensive
            return STATE_IDLE

    @property
    def icon(self) -> str:
        """Return the sensor icon."""
        state = self.coordinator.state
        if getattr(state, "flame", None):
            return "mdi:fire"
        return "mdi:radiator-off"

    @property
    def extra_state_attributes(self) -> dict[str, Any]:
        """Return the raw Webasto attributes."""
        try:
            attrs = self.coordinator.state.get_webasto_attrs()
        except Exception:  # pragma: no cover - defensive
            return {}
        if not isinstance(attrs, dict):
            return {}
        return dict(attrs)


class HehkuBusCommandSensor(HehkuBusEntity, SensorEntity):
    """Report the last command sent to the ESP32."""

    _attr_icon = "mdi:console-network"

    def __init__(self, coordinator) -> None:
        """Initialize the sensor."""
        super().__init__(coordinator)
        suffix = "command"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Command"
        self.entity_id = f"sensor.{coordinator.device_id}_{suffix}"

    @property
    def available(self) -> bool:
        """The command sensor is always available."""
        return True

    @property
    def native_value(self) -> str | None:
        """Return the command state."""
        try:
            cmd, _attrs = self.coordinator.get_command_state_and_attrs()
        except Exception:  # pragma: no cover - defensive
            return None
        if cmd is None:
            return None
        return str(cmd)

    @property
    def extra_state_attributes(self) -> dict[str, Any]:
        """Return the command attributes."""
        try:
            _cmd, attrs = self.coordinator.get_command_state_and_attrs()
        except Exception:  # pragma: no cover - defensive
            return {}
        if not isinstance(attrs, dict):
            return {}
        return dict(attrs)


class HehkuBusBatteryVoltageSensor(HehkuBusEntity, SensorEntity):
    """Report the battery voltage."""

    _attr_device_class = SensorDeviceClass.VOLTAGE
    _attr_state_class = SensorStateClass.MEASUREMENT
    _attr_native_unit_of_measurement = "V"
    _attr_suggested_display_precision = 2

    def __init__(self, coordinator) -> None:
        """Initialize the sensor."""
        super().__init__(coordinator)
        suffix = "battery_voltage"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Battery Voltage"
        self.entity_id = f"sensor.{coordinator.device_id}_{suffix}"

    @property
    def available(self) -> bool:
        """Only available when a voltage has been reported."""
        return getattr(self.coordinator.state, "battery_v", None) is not None

    @property
    def native_value(self) -> float | None:
        """Return the battery voltage."""
        value = getattr(self.coordinator.state, "battery_v", None)
        if value is None:
            return None
        try:
            return float(value)
        except (TypeError, ValueError):
            return None


class HehkuBusCoolantTemperatureSensor(HehkuBusEntity, SensorEntity):
    """Report the coolant temperature."""

    _attr_device_class = SensorDeviceClass.TEMPERATURE
    _attr_state_class = SensorStateClass.MEASUREMENT
    _attr_native_unit_of_measurement = "\u00b0C"
    _attr_suggested_display_precision = 1

    def __init__(self, coordinator) -> None:
        """Initialize the sensor."""
        super().__init__(coordinator)
        suffix = "coolant_temperature"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Coolant Temperature"
        self.entity_id = f"sensor.{coordinator.device_id}_{suffix}"

    @property
    def available(self) -> bool:
        """Unavailable while the coolant temperature is null."""
        return getattr(self.coordinator.state, "coolant_c", None) is not None

    @property
    def native_value(self) -> float | None:
        """Return the coolant temperature."""
        value = getattr(self.coordinator.state, "coolant_c", None)
        if value is None:
            return None
        try:
            return float(value)
        except (TypeError, ValueError):
            return None


class HehkuBusRssiSensor(HehkuBusEntity, SensorEntity):
    """Report the Wi-Fi signal strength."""

    _attr_icon = "mdi:signal"
    _attr_state_class = SensorStateClass.MEASUREMENT

    def __init__(self, coordinator) -> None:
        """Initialize the sensor."""
        super().__init__(coordinator)
        suffix = "rssi"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Signal (RSSI)"
        self.entity_id = f"sensor.{coordinator.device_id}_{suffix}"

    @property
    def available(self) -> bool:
        """Only available when RSSI has been reported."""
        return getattr(self.coordinator.state, "rssi", None) is not None

    @property
    def native_value(self) -> int | None:
        """Return the RSSI value."""
        value = getattr(self.coordinator.state, "rssi", None)
        if value is None:
            return None
        try:
            return int(value)
        except (TypeError, ValueError):
            return None

    @property
    def extra_state_attributes(self) -> dict[str, Any]:
        """Return the connected network name."""
        return {"net": getattr(self.coordinator.state, "net", None)}


class HehkuBusFirmwareSensor(HehkuBusEntity, SensorEntity):
    """Report the firmware version."""

    _attr_icon = "mdi:chip"

    def __init__(self, coordinator) -> None:
        """Initialize the sensor."""
        super().__init__(coordinator)
        suffix = "firmware"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Firmware"
        self.entity_id = f"sensor.{coordinator.device_id}_{suffix}"

    @property
    def available(self) -> bool:
        """Only available when a firmware version is known."""
        return getattr(self.coordinator.state, "fw", None) is not None

    @property
    def native_value(self) -> str | None:
        """Return the firmware version."""
        value = getattr(self.coordinator.state, "fw", None)
        if value is None:
            return None
        return str(value)


class HehkuBusLastSeenSensor(HehkuBusEntity, SensorEntity):
    """Report the last time the device checked in."""

    _attr_icon = "mdi:clock-check-outline"
    _attr_device_class = SensorDeviceClass.TIMESTAMP

    def __init__(self, coordinator) -> None:
        """Initialize the sensor."""
        super().__init__(coordinator)
        suffix = "last_seen"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Last Seen"
        self.entity_id = f"sensor.{coordinator.device_id}_{suffix}"

    @property
    def available(self) -> bool:
        """Only available when a timestamp has been reported."""
        return getattr(self.coordinator.state, "last_seen", None) is not None

    @property
    def native_value(self) -> datetime | None:
        """Return the last seen timestamp."""
        raw = getattr(self.coordinator.state, "last_seen", None)
        if not raw:
            return None
        parsed = dt_util.parse_datetime(str(raw))
        if parsed is None:
            _LOGGER.debug("Could not parse last_seen value: %s", raw)
            return None
        return dt_util.as_local(parsed)


class HehkuBusOperatingStateSensor(HehkuBusEntity, SensorEntity):
    """Report the human-readable Webasto W-Bus operating state."""

    _attr_icon = "mdi:state-machine"

    def __init__(self, coordinator) -> None:
        """Initialize the sensor."""
        super().__init__(coordinator)
        suffix = "operating_state"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Operating State"
        self.entity_id = f"sensor.{coordinator.device_id}_{suffix}"

    @property
    def available(self) -> bool:
        """Only available when an operating state has been reported."""
        return getattr(self.coordinator.state, "op_state", None) is not None

    @property
    def native_value(self) -> str | None:
        """Return the human-readable operating state."""
        return operating_state_name(getattr(self.coordinator.state, "op_state", None))

    @property
    def extra_state_attributes(self) -> dict[str, Any]:
        """Return the raw numeric op_state."""
        raw = getattr(self.coordinator.state, "op_state", None)
        return {
            "op_state": raw,
            "op_state_hex": f"0x{int(raw):02X}" if raw is not None else None,
        }


class HehkuBusFaultSensor(HehkuBusEntity, SensorEntity):
    """Report the Webasto W-Bus fault/error status."""

    def __init__(self, coordinator) -> None:
        """Initialize the sensor."""
        super().__init__(coordinator)
        suffix = "fault"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Fault"
        self.entity_id = f"sensor.{coordinator.device_id}_{suffix}"

    @property
    def available(self) -> bool:
        """Only available when fault telemetry has been reported."""
        state = self.coordinator.state
        return (
            getattr(state, "err_code", None) is not None
            or getattr(state, "err_count", None) is not None
        )

    @property
    def icon(self) -> str:
        """Return alert icon when a fault is present, check icon when OK."""
        if self.native_value in (None, "OK"):
            return "mdi:check-circle-outline"
        return "mdi:alert-circle-outline"

    @property
    def native_value(self) -> str | None:
        """Return human-readable fault status (supports multiple stored faults)."""
        state = self.coordinator.state
        ignore_rf = bool(getattr(state, "ignore_rf_remote_fault", False))
        return fault_codes_summary(
            getattr(state, "err_codes", None),
            getattr(state, "err_code", None),
            getattr(state, "err_count", None),
            ignored_codes={WBUS_FAULT_RF_REMOTE_COMM} if ignore_rf else None,
        )

    @property
    def extra_state_attributes(self) -> dict[str, Any]:
        """Return raw fault code(s), hex codes, decoded list, and stored fault count."""
        state = self.coordinator.state
        raw_code = getattr(state, "err_code", None)
        raw_codes = getattr(state, "err_codes", None) or []
        return {
            "err_code": raw_code,
            "err_code_hex": f"0x{int(raw_code):02X}" if raw_code is not None else None,
            "err_count": getattr(state, "err_count", None),
            "err_codes": list(raw_codes),
            "err_codes_hex": [f"0x{int(c):02X}" for c in raw_codes],
            "faults": [fault_code_name(int(c), 1) for c in raw_codes],
            "ignore_rf_remote_fault": bool(
                getattr(state, "ignore_rf_remote_fault", False)
            ),
        }
