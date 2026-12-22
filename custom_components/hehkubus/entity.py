"""Base entity for the HehkuBus integration."""

from __future__ import annotations

from homeassistant.core import callback
from homeassistant.helpers.device_registry import DeviceInfo
from homeassistant.helpers.dispatcher import async_dispatcher_connect
from homeassistant.helpers.entity import Entity

from .coordinator import HehkuBusCoordinator


class HehkuBusEntity(Entity):
    """Base entity for a HehkuBus device."""

    _attr_has_entity_name = True
    _attr_should_poll = False

    def __init__(self, coordinator: HehkuBusCoordinator) -> None:
        """Initialize the entity."""
        self.coordinator = coordinator
        self._attr_device_info: DeviceInfo = coordinator.device_info
        self._attr_unique_id = (
            f"{coordinator.device_id}-{type(self).__name__.lower()}"
        )

    async def async_added_to_hass(self) -> None:
        """Register for coordinator updates."""
        self.async_on_remove(
            async_dispatcher_connect(
                self.hass,
                self.coordinator.signal_update,
                self._handle_coordinator_update,
            )
        )

    @callback
    def _handle_coordinator_update(self) -> None:
        """Handle updated data from the coordinator."""
        self.async_write_ha_state()

    @property
    def available(self) -> bool:
        """Return True when the coordinator is available."""
        return True
