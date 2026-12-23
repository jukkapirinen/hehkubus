"""Constants for the HehkuBus integration."""

from __future__ import annotations

DOMAIN = "hehkubus"

PLATFORMS = ["sensor", "switch", "number", "time", "select"]

CONF_DEVICE_NAME = "device_name"
CONF_DEVICE_ID = "device_id"
CONF_WEBHOOK_ID = "webhook_id"
CONF_IGNORE_RF_REMOTE_FAULT = "ignore_rf_remote_fault"

WBUS_FAULT_RF_REMOTE_COMM = 0x12

DEFAULT_DEVICE_NAME = "HehkuBus Webasto"
DEFAULT_DEVICE_ID = "hehkubus"

DEFAULT_DURATION_MIN = 30
MIN_DURATION_MIN = 5
MAX_DURATION_MIN = 60
STEP_DURATION_MIN = 5

DEFAULT_POLL_INTERVAL_MIN = 60
MIN_POLL_INTERVAL_MIN = 10
MAX_POLL_INTERVAL_MIN = 120
STEP_POLL_INTERVAL_MIN = 10

DEFAULT_DEPARTURE_TIME = "07:30"

MIN_SLEEP_SEC = 60
MAX_SLEEP_SEC = 7200
PRE_START_WAKE_LEAD_SEC = 180

OTA_RESET_DELAY_SEC = 15
OTA_CHANNELS = ("main", "test")
DEFAULT_OTA_CHANNEL = "main"

CMD_START = "start"
CMD_STOP = "stop"
CMD_OTA = "ota"
CMD_NONE = "none"

STATE_HEATING = "heating"
STATE_IDLE = "idle"

SIGNAL_UPDATE_PREFIX = "hehkubus_update_"

DEVICE_ID_REGEX = r"^[a-z0-9_]+$"
