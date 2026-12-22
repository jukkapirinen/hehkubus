"""Switches for the HehkuBus integration."""

from __future__ import annotations

from typing import Any

from homeassistant.components.switch import SwitchEntity
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback
from homeassistant.helpers.restore_state import RestoreEntity

from .const import DOMAIN
from .entity import HehkuBusEntity


async def async_setup_entry(
    hass: HomeAssistant,
    entry: ConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    """Set up the HehkuBus switch platform for a config entry."""
    coordinator = hass.data[DOMAIN][entry.entry_id]

    async_add_entities(
        [
            HehkuBusHeatSwitch(coordinator),
            HehkuBusScheduleSwitch(coordinator),
            HehkuBusOtaSwitch(coordinator),
        ]
    )


class HehkuBusHeatSwitch(HehkuBusEntity, SwitchEntity, RestoreEntity):
    """Turn the Webasto heater on or off."""

    _attr_icon = "mdi:radiator"

    def __init__(self, coordinator) -> None:
        """Initialize the switch."""
        super().__init__(coordinator)
        suffix = "heat"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Heat"
        self.entity_id = f"switch.{coordinator.device_id}_{suffix}"
        self._attr_is_on = False

    async def async_added_to_hass(self) -> None:
        """Restore the last known state."""
        await super().async_added_to_hass()
        last_state = await self.async_get_last_state()
        if last_state is not None and last_state.state in ("on", "off"):
            restored = last_state.state == "on"
            self._attr_is_on = restored
            self.coordinator.state.heat = restored
            self.coordinator.async_notify()
        else:
            self.async_write_ha_state()

    @property
    def is_on(self) -> bool:
        """Return True when heating is enabled."""
        return bool(getattr(self.coordinator.state, "heat", False))

    async def async_turn_on(self, **kwargs: Any) -> None:
        """Enable heating."""
        self.coordinator.set_heat(True)

    async def async_turn_off(self, **kwargs: Any) -> None:
        """Disable heating."""
        self.coordinator.set_heat(False)


class HehkuBusScheduleSwitch(HehkuBusEntity, SwitchEntity, RestoreEntity):
    """Enable or disable the departure schedule."""

    _attr_icon = "mdi:calendar-clock"

    def __init__(self, coordinator) -> None:
        """Initialize the switch."""
        super().__init__(coordinator)
        suffix = "schedule_enabled"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "Departure Schedule"
        self.entity_id = f"switch.{coordinator.device_id}_{suffix}"
        self._attr_is_on = False

    async def async_added_to_hass(self) -> None:
        """Restore the last known state."""
        await super().async_added_to_hass()
        last_state = await self.async_get_last_state()
        if last_state is not None and last_state.state in ("on", "off"):
            restored = last_state.state == "on"
            self._attr_is_on = restored
            self.coordinator.state.schedule_enabled = restored
            self.coordinator._sync_schedule_ticker()
            self.coordinator.async_notify()
        else:
            self.async_write_ha_state()

    @property
    def is_on(self) -> bool:
        """Return True when the schedule is enabled."""
        return bool(getattr(self.coordinator.state, "schedule_enabled", False))

    async def async_turn_on(self, **kwargs: Any) -> None:
        """Enable the departure schedule."""
        self.coordinator.set_schedule_enabled(True)

    async def async_turn_off(self, **kwargs: Any) -> None:
        """Disable the departure schedule."""
        self.coordinator.set_schedule_enabled(False)


class HehkuBusOtaSwitch(HehkuBusEntity, SwitchEntity, RestoreEntity):
    """Allow or block OTA firmware updates."""

    _attr_icon = "mdi:update"

    def __init__(self, coordinator) -> None:
        """Initialize the switch."""
        super().__init__(coordinator)
        suffix = "ota_update"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "OTA Update"
        self.entity_id = f"switch.{coordinator.device_id}_{suffix}"
        self._attr_is_on = False

    async def async_added_to_hass(self) -> None:
        """Restore the last known state."""
        await super().async_added_to_hass()
        last_state = await self.async_get_last_state()
        if last_state is not None and last_state.state in ("on", "off"):
            restored = last_state.state == "on"
            self._attr_is_on = restored
            self.coordinator.state.ota_update = restored
            self.coordinator.async_notify()
        else:
            self.async_write_ha_state()

    @property
    def is_on(self) -> bool:
        """Return True when OTA updates are allowed."""
        return bool(getattr(self.coordinator.state, "ota_update", False))

    async def async_turn_on(self, **kwargs: Any) -> None:
        """Allow OTA updates."""
        self.coordinator.set_ota_update(True)

    async def async_turn_off(self, **kwargs: Any) -> None:
        """Block OTA updates."""
        self.coordinator.set_ota_update(False)
