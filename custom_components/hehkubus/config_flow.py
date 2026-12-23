"""Config flow for the HehkuBus integration."""

from __future__ import annotations

import json
from typing import Any

import voluptuous as vol

from homeassistant.config_entries import (
    ConfigEntry,
    ConfigFlow,
    OptionsFlow,
)
from homeassistant.core import callback
from homeassistant.data_entry_flow import FlowResult
from homeassistant.helpers import config_validation as cv

from .const import (
    CONF_DEVICE_ID,
    CONF_DEVICE_NAME,
    CONF_IGNORE_RF_REMOTE_FAULT,
    CONF_WEBHOOK_ID,
    DEFAULT_DEVICE_ID,
    DEFAULT_DEVICE_NAME,
    DOMAIN,
)
from .core import build_config_json_snippet, validate_device_id


def _snippet_json(device_id: str, webhook_id: str) -> str:
    """Return the pretty printed hehkubus-config.json snippet."""
    return json.dumps(build_config_json_snippet(device_id, webhook_id), indent=2)


class HehkuBusConfigFlow(ConfigFlow, domain=DOMAIN):
    """Handle the HehkuBus config flow (multi device capable)."""

    VERSION = 1

    def __init__(self) -> None:
        """Initialize the flow."""
        self._pending_entry: dict[str, str] = {}

    async def async_step_user(
        self, user_input: dict[str, Any] | None = None
    ) -> FlowResult:
        """Handle the user step."""
        errors: dict[str, str] = {}

        if user_input is not None:
            raw_device_id = str(user_input.get(CONF_DEVICE_ID) or "").strip()
            device_name = str(user_input.get(CONF_DEVICE_NAME) or "").strip()
            webhook_id = str(user_input.get(CONF_WEBHOOK_ID) or "").strip()

            try:
                device_id = validate_device_id(raw_device_id)
            except ValueError:
                errors[CONF_DEVICE_ID] = "invalid_device_id"
            else:
                await self.async_set_unique_id(device_id)
                self._abort_if_unique_id_configured()

                if not webhook_id:
                    from homeassistant.components import webhook as webhook_helper

                    webhook_id = webhook_helper.async_generate_id()
                else:
                    existing_webhooks = {
                        str({**e.data, **e.options}.get(CONF_WEBHOOK_ID) or "").strip()
                        for e in self._async_current_entries()
                    }
                    if webhook_id in existing_webhooks:
                        errors[CONF_WEBHOOK_ID] = "webhook_id_in_use"

                if not errors:
                    if not device_name:
                        device_name = DEFAULT_DEVICE_NAME

                    self._pending_entry = {
                        CONF_DEVICE_NAME: device_name,
                        CONF_DEVICE_ID: device_id,
                        CONF_WEBHOOK_ID: webhook_id,
                    }
                    return await self.async_step_setup_info()

        return self.async_show_form(
            step_id="user",
            data_schema=vol.Schema(
                {
                    vol.Required(
                        CONF_DEVICE_NAME, default=DEFAULT_DEVICE_NAME
                    ): cv.string,
                    vol.Required(
                        CONF_DEVICE_ID, default=DEFAULT_DEVICE_ID
                    ): cv.string,
                    vol.Optional(CONF_WEBHOOK_ID, default=""): cv.string,
                }
            ),
            errors=errors,
            description_placeholders={
                "device_id": DEFAULT_DEVICE_ID,
            },
        )

    async def async_step_setup_info(
        self, user_input: dict[str, Any] | None = None
    ) -> FlowResult:
        """Show the ready-to-import device configuration and create the entry."""
        if not self._pending_entry:
            return await self.async_step_user()

        if user_input is not None:
            data = dict(self._pending_entry)
            return self.async_create_entry(
                title=data[CONF_DEVICE_NAME],
                data=data,
                options={},
            )

        device_id = self._pending_entry[CONF_DEVICE_ID]
        webhook_id = self._pending_entry[CONF_WEBHOOK_ID]

        return self.async_show_form(
            step_id="setup_info",
            data_schema=vol.Schema({}),
            description_placeholders={
                "device_id": device_id,
                "webhook_id": webhook_id,
                "config_json": _snippet_json(device_id, webhook_id),
            },
        )

    @staticmethod
    @callback
    def async_get_options_flow(config_entry: ConfigEntry) -> HehkuBusOptionsFlowHandler:
        """Return the options flow handler."""
        return HehkuBusOptionsFlowHandler()


class HehkuBusOptionsFlowHandler(OptionsFlow):
    """Handle HehkuBus options."""

    async def async_step_init(
        self, user_input: dict[str, Any] | None = None
    ) -> FlowResult:
        """Manage the options."""
        if user_input is not None:
            return self.async_create_entry(
                title="",
                data={
                    CONF_IGNORE_RF_REMOTE_FAULT: bool(
                        user_input.get(CONF_IGNORE_RF_REMOTE_FAULT, False)
                    ),
                },
            )

        data = {**self.config_entry.data, **self.config_entry.options}
        device_id = str(data.get(CONF_DEVICE_ID) or "")
        webhook_id = str(data.get(CONF_WEBHOOK_ID) or "")
        ignore_rf = bool(data.get(CONF_IGNORE_RF_REMOTE_FAULT, False))

        return self.async_show_form(
            step_id="init",
            data_schema=vol.Schema(
                {
                    vol.Optional(
                        CONF_IGNORE_RF_REMOTE_FAULT, default=ignore_rf
                    ): cv.boolean,
                }
            ),
            description_placeholders={
                "device_id": device_id,
                "webhook_id": webhook_id,
                "config_json": _snippet_json(device_id, webhook_id),
            },
        )
