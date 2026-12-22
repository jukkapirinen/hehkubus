"""Number entities for the HehkuBus integration."""

from __future__ import annotations

from typing import Any

from homeassistant.components.number import NumberEntity, NumberMode
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback
from homeassistant.helpers.restore_state import RestoreEntity

from .const import (
    DEFAULT_DURATION_MIN,
    DEFAULT_POLL_INTERVAL_MIN,
    DOMAIN,
    MAX_DURATION_MIN,
    MAX_POLL_INTERVAL_MIN,
    MIN_DURATION_MIN,
    MIN_POLL_INTERVAL_MIN,
    STEP_DURATION_MIN,
    STEP_POLL_INTERVAL_MIN,
)
from .entity import HehkuBusEntity


async def async_setup_entry(
    hass: HomeAssistant,
    entry: ConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    """Set up the HehkuBus number platform for a config entry."""
    coordinator = hass.data[DOMAIN][entry.entry_id]

    async_add_entities(
        [
            HehkuBusDurationNumber(coordinator),
            HehkuBusPollIntervalNumber(coordinator),
        ]
    )


class HehkuBusDurationNumber(HehkuBusEntity, NumberEntity, RestoreEntity):
    """Set the heating duration in minutes."""

    _attr_icon = "mdi:timer"
    _attr_mode = NumberMode.SLIDER
    _attr_native_min_value = float(MIN_DURATION_MIN)
    _attr_native_max_value = float(MAX_DURATION_MIN)
    _attr_native_step = float(STEP_DURATION_MIN)
    _attr_native_unit_of_measurement = "min"

    def __init__(self, coordinator) -> None:
        """Initialize the number entity."""
        super().__init__(coordinator)
        suffix = "duration"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Heating Duration"
        self.entity_id = f"number.{coordinator.device_id}_{suffix}"
        self._attr_native_value = float(DEFAULT_DURATION_MIN)

    async def async_added_to_hass(self) -> None:
        """Restore the last known value."""
        await super().async_added_to_hass()
        last_state = await self.async_get_last_state()
        if last_state is not None and last_state.state not in (
            "unknown",
            "unavailable",
            "none",
        ):
            try:
                value = float(last_state.state)
            except (TypeError, ValueError):
                value = None
            if value is not None:
                clamped = self._clamp(value)
                self._attr_native_value = clamped
                self.coordinator.state.set_duration(int(round(clamped)))
                self.coordinator.async_notify()
                return
        self.async_write_ha_state()

    def _clamp(self, value: float) -> float:
        """Clamp and snap a value to the supported range."""
        value = max(float(self._attr_native_min_value), value)
        value = min(float(self._attr_native_max_value), value)
        step = float(self._attr_native_step)
        if step > 0:
            base = float(self._attr_native_min_value)
            value = base + round((value - base) / step) * step
        return round(value, 3)

    @property
    def native_value(self) -> float | None:
        """Return the configured heating duration."""
        value = getattr(self.coordinator.state, "duration_min", None)
        if value is None:
            return self._attr_native_value
        try:
            return float(value)
        except (TypeError, ValueError):
            return self._attr_native_value

    async def async_set_native_value(self, value: float) -> None:
        """Update the heating duration."""
        clamped = self._clamp(float(value))
        self._attr_native_value = clamped
        self.coordinator.set_duration(int(round(clamped)))


class HehkuBusPollIntervalNumber(HehkuBusEntity, NumberEntity, RestoreEntity):
    """Set the check-in (poll) interval in minutes."""

    _attr_icon = "mdi:sleep"
    _attr_mode = NumberMode.SLIDER
    _attr_native_min_value = float(MIN_POLL_INTERVAL_MIN)
    _attr_native_max_value = float(MAX_POLL_INTERVAL_MIN)
    _attr_native_step = float(STEP_POLL_INTERVAL_MIN)
    _attr_native_unit_of_measurement = "min"

    def __init__(self, coordinator) -> None:
        """Initialize the number entity."""
        super().__init__(coordinator)
        suffix = "poll_interval"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Check-In Interval"
        self.entity_id = f"number.{coordinator.device_id}_{suffix}"
        self._attr_native_value = float(DEFAULT_POLL_INTERVAL_MIN)

    async def async_added_to_hass(self) -> None:
        """Restore the last known value."""
        await super().async_added_to_hass()
        last_state = await self.async_get_last_state()
        if last_state is not None and last_state.state not in (
            "unknown",
            "unavailable",
            "none",
        ):
            try:
                value = float(last_state.state)
            except (TypeError, ValueError):
                value = None
            if value is not None:
                clamped = self._clamp(value)
                self._attr_native_value = clamped
                self.coordinator.state.set_poll_interval(int(round(clamped)))
                self.coordinator.async_notify()
                return
        self.async_write_ha_state()

    def _clamp(self, value: float) -> float:
        """Clamp and snap a value to the supported range."""
        value = max(float(self._attr_native_min_value), value)
        value = min(float(self._attr_native_max_value), value)
        step = float(self._attr_native_step)
        if step > 0:
            base = float(self._attr_native_min_value)
            value = base + round((value - base) / step) * step
        return round(value, 3)

    @property
    def native_value(self) -> float | None:
        """Return the configured check-in interval."""
        value = getattr(self.coordinator.state, "poll_interval_min", None)
        if value is None:
            return self._attr_native_value
        try:
            return float(value)
        except (TypeError, ValueError):
            return self._attr_native_value

    async def async_set_native_value(self, value: float) -> None:
        """Update the check-in interval."""
        clamped = self._clamp(float(value))
        self._attr_native_value = clamped
        self.coordinator.set_poll_interval(int(round(clamped)))
