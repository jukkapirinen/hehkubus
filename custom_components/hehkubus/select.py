"""Select entities for the HehkuBus integration."""

from __future__ import annotations

import logging
from typing import Any

from homeassistant.components.select import SelectEntity
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback
from homeassistant.helpers.restore_state import RestoreEntity

from .const import DEFAULT_OTA_CHANNEL, DOMAIN, OTA_CHANNELS
from .entity import HehkuBusEntity

_LOGGER = logging.getLogger(__name__)


async def async_setup_entry(
    hass: HomeAssistant,
    entry: ConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    """Set up the HehkuBus select platform for a config entry."""
    coordinator = hass.data[DOMAIN][entry.entry_id]

    async_add_entities([HehkuBusOtaChannelSelect(coordinator)])


class HehkuBusOtaChannelSelect(HehkuBusEntity, SelectEntity, RestoreEntity):
    """Select the OTA firmware channel."""

    _attr_icon = "mdi:source-branch"
    _attr_options = list(OTA_CHANNELS)

    def __init__(self, coordinator) -> None:
        """Initialize the select entity."""
        super().__init__(coordinator)
        suffix = "ota_channel"
        self._attr_unique_id = f"{coordinator.device_id}_{suffix}"
        self._attr_name = "OTA Channel"
        self.entity_id = f"select.{coordinator.device_id}_{suffix}"
        self._attr_current_option = DEFAULT_OTA_CHANNEL

    async def async_added_to_hass(self) -> None:
        """Restore the last known option."""
        await super().async_added_to_hass()
        last_state = await self.async_get_last_state()
        if last_state is not None and last_state.state in self._attr_options:
            self._attr_current_option = last_state.state
            self.coordinator.state.set_ota_channel(last_state.state)
            self.coordinator.async_notify()
        else:
            self.async_write_ha_state()

    @property
    def current_option(self) -> str | None:
        """Return the active OTA channel."""
        value = getattr(self.coordinator.state, "ota_channel", None)
        if value in self._attr_options:
            return value
        return self._attr_current_option

    async def async_select_option(self, option: str) -> None:
        """Update the OTA channel."""
        if option not in self._attr_options:
            _LOGGER.debug("Ignoring unsupported OTA channel: %s", option)
            return
        self._attr_current_option = option
        self.coordinator.set_ota_channel(option)
