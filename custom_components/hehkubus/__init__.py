"""The HehkuBus integration."""

from __future__ import annotations

from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.helpers import config_validation as cv

from .const import DOMAIN, PLATFORMS
from .coordinator import HehkuBusCoordinator

CONFIG_SCHEMA = cv.config_entry_only_config_schema(DOMAIN)


def _get_coordinator(hass: HomeAssistant, entry: ConfigEntry) -> HehkuBusCoordinator | None:
    """Return the coordinator for *entry*, if it is loaded."""
    data = hass.data.get(DOMAIN) or {}
    coordinator = data.get(entry.entry_id)
    return coordinator if isinstance(coordinator, HehkuBusCoordinator) else None


async def async_setup_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    """Set up HehkuBus from a config entry."""
    coordinator = HehkuBusCoordinator(hass, entry)

    hass.data.setdefault(DOMAIN, {})[entry.entry_id] = coordinator

    coordinator.async_register_webhook()

    await hass.config_entries.async_forward_entry_setups(entry, PLATFORMS)

    entry.async_on_unload(entry.add_update_listener(_async_update_listener))

    return True


async def async_unload_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    """Unload a HehkuBus config entry."""
    unload_ok = await hass.config_entries.async_unload_platforms(entry, PLATFORMS)

    if unload_ok:
        coordinator = _get_coordinator(hass, entry)
        if coordinator is not None:
            coordinator.async_unregister_webhook()
            coordinator.async_cancel_timers()

        data = hass.data.get(DOMAIN) or {}
        data.pop(entry.entry_id, None)
        if not data:
            hass.data.pop(DOMAIN, None)

    return unload_ok


async def _async_update_listener(hass: HomeAssistant, entry: ConfigEntry) -> None:
    """Reload the config entry when its options change."""
    await hass.config_entries.async_reload(entry.entry_id)
