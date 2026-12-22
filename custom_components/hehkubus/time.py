"""Time entities for the HehkuBus integration."""

from __future__ import annotations

from datetime import time
from typing import Any

from homeassistant.components.time import TimeEntity
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback
from homeassistant.helpers.restore_state import RestoreEntity

from .const import DEFAULT_DEPARTURE_TIME, DOMAIN
from .core import parse_departure_time
from .entity import HehkuBusEntity


async def async_setup_entry(
    hass: HomeAssistant,
    entry: ConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    """Set up the HehkuBus time platform for a config entry."""
    coordinator = hass.data[DOMAIN][entry.entry_id]

    async_add_entities([HehkuBusDepartureTime(coordinator)])


class HehkuBusDepartureTime(HehkuBusEntity, TimeEntity, RestoreEntity):
    """Set the desired departure time."""

    _attr_icon = "mdi:clock-time-seven"

    def __init__(self, coordinator) -> None:
        """Initialize the time entity."""
        super().__init__(coordinator)
        suffix = "departure"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Departure Time"
        self.entity_id = f"time.{coordinator.device_id}_{suffix}"
        self._attr_native_value = parse_departure_time(DEFAULT_DEPARTURE_TIME)

    async def async_added_to_hass(self) -> None:
        """Restore the last known departure time."""
        await super().async_added_to_hass()
        last_state = await self.async_get_last_state()
        if last_state is not None and last_state.state not in (
            "unknown",
            "unavailable",
            "none",
        ):
            try:
                parsed = parse_departure_time(str(last_state.state))
            except Exception:  # pragma: no cover - defensive
                parsed = None
            if parsed is not None:
                self._attr_native_value = parsed
                self.coordinator.state.departure_time = parsed
                self.coordinator.async_notify()
                return
        self.async_write_ha_state()

    @property
    def native_value(self) -> Any:
        """Return the configured departure time."""
        value = getattr(self.coordinator.state, "departure_time", None)
        if value is None:
            return self._attr_native_value
        if isinstance(value, time):
            return value
        try:
            return parse_departure_time(str(value))
        except Exception:  # pragma: no cover - defensive
            return self._attr_native_value

    async def async_set_value(self, value: Any) -> None:
        """Update the departure time."""
        if isinstance(value, time):
            self._attr_native_value = value
            self.coordinator.set_departure_time(value)
