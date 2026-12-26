#include "heater_ctrl.h"

#include <stdio.h>
#include <string.h>

#include "wbus_proto.h"

namespace ctrl {

HeaterController::HeaterController(IWbus& wbus,
                                   IHaClient& haClient,
                                   ISmsReply& sms,
                                   IStatusLed& led,
                                   const Config& cfg)
    : _wbus(wbus),
      _ha(haClient),
      _sms(sms),
      _led(led),
      _cfg(cfg),
      _targetMinutes(cfg.defaultHeatMin),
      _nextSleepSec(cfg.defaultSleepSec) {}

ha::Telemetry HeaterController::collectTelemetry(const char* wakeReason) {
    ha::Telemetry t;
    t.heatingActive = _heatingActive;
    t.wakeReason = wakeReason;
    t.fwVersion = (_cfg.fwVersion != nullptr) ? _cfg.fwVersion : "";

    int16_t coolant = 0;
    uint16_t battMv = 0;
    bool flame = false;
    if (_wbus.readBasicSensors(&coolant, &battMv, &flame)) {
        t.coolantTempC = coolant;
        t.hasCoolant = true;
        t.batteryMv = battMv;
        t.flame = flame;
    }

    uint8_t opState = 0;
    if (_wbus.readOpState(&opState)) {
        t.opState = opState;
    }

    uint8_t errCount = 0;
    uint8_t errCode = 0;
    uint8_t errCodesLen = 0;
    if (_wbus.readErrors(&errCount, &errCode, t.errCodes, ha::Telemetry::MAX_ERR_CODES, &errCodesLen)) {
        t.hasErrors = true;
        t.errCount = errCount;
        t.errCode = errCode;
        t.errCodesLen = errCodesLen;
    }

    return t;
}

bool HeaterController::isHeaterAlreadyRunning(const ha::Telemetry& t) {
    if (t.flame) {
        return true;
    }
    switch (t.opState) {
        case 0x05:  // Combustion (part load)
        case 0x06:  // Combustion (full load) / T91 Pin 3 active
        case 0x07:  // Fuel supply
        case 0x1F:  // Controlled operation
        case 0x21:  // Soft start
        case 0x24:  // Start
        case 0x25:  // Stabilization
        case 0x26:  // Start ramp
        case 0x2E:  // Glowing
        case 0x34:  // Ignition
        case 0x5F:  // Combustion process
        case 0x62:  // Ramp full load
            return true;
        default:
            return false;
    }
}

void HeaterController::beginHeating(uint8_t minutes, uint32_t nowMs) {
    _targetMinutes = (minutes >= 1 && minutes <= 60) ? minutes : _cfg.defaultHeatMin;
    _heatingActive = true;
    _externalSession = false;
    _heatStartMs = nowMs;
    _lastKeepAliveMs = nowMs;
    _lastHaPollMs = nowMs;
    _consecutiveStopReads = 0;
    _led.setHeatLed(true);

    _wbus.setTransceiverActive(true);
    _wbus.sendWakeBreak();
    _wbus.startParkingHeat(_targetMinutes);
}

void HeaterController::adoptExternalHeating(uint8_t minutes, uint32_t nowMs) {
    // Heater is already running (started by car timer, dash button, or T91 fob):
    // skip sending a duplicate start command/pulse and monitor until it finishes (or HA stops it).
    _targetMinutes = (minutes >= 1 && minutes <= 60) ? minutes : _cfg.defaultHeatMin;
    _heatingActive = true;
    _externalSession = true;
    _heatStartMs = nowMs;
    _lastKeepAliveMs = nowMs;
    _lastHaPollMs = nowMs;
    _consecutiveStopReads = 0;
    _led.setHeatLed(true);
    _wbus.setTransceiverActive(true);
}

void HeaterController::endHeating(bool sendStopFrame) {
    _heatingActive = false;
    _externalSession = false;
    _consecutiveStopReads = 0;
    _led.setHeatLed(false);

    if (sendStopFrame) {
        _wbus.stopHeater();
    }
    _wbus.setTransceiverActive(false);
}

void HeaterController::pollHaAndAct(const char* wakeReason, uint32_t nowMs) {
    const ha::Telemetry t = collectTelemetry(wakeReason);
    ha::Reply reply;
    if (!_ha.pollHomeAssistant(t, reply)) {
        return;
    }

    _nextSleepSec = reply.sleepSec;

    if (reply.cmd == ha::Command::Start && !_heatingActive) {
        if (isHeaterAlreadyRunning(t)) {
            adoptExternalHeating(reply.durationMin, nowMs);
        } else {
            beginHeating(reply.durationMin, nowMs);
        }
        _ha.pushTelemetry(collectTelemetry("state_change"));
    } else if (reply.cmd == ha::Command::Stop && _heatingActive) {
        endHeating(true);
        _ha.pushTelemetry(collectTelemetry("state_change"));
    } else if (reply.cmd == ha::Command::Ota && !_heatingActive) {
        _ha.onOtaRequested(reply.otaChannel[0] != '\0' ? reply.otaChannel : nullptr);
    }
}

void HeaterController::onWhitelistedCall(uint32_t nowMs) {
    pollHaAndAct("call", nowMs);
}

void HeaterController::onWhitelistedSms(const char* sender,
                                        const modem::SmsCommand& cmd,
                                        uint32_t nowMs) {
    char reply[144] = {0};

    switch (cmd.action) {
        case modem::SmsAction::Start: {
            const ha::Telemetry pre = collectTelemetry("sms");
            if (!_heatingActive && isHeaterAlreadyRunning(pre)) {
                adoptExternalHeating(cmd.durationMin, nowMs);
                snprintf(reply, sizeof(reply), "HehkuBus: Already running (monitoring)");
            } else {
                beginHeating(cmd.durationMin, nowMs);
                snprintf(reply, sizeof(reply), "HehkuBus: Heating STARTED (%u min)",
                         static_cast<unsigned>(_targetMinutes));
            }
            _sms.sendSms(sender, reply);
            _ha.pushTelemetry(collectTelemetry("sms"));
            return;
        }

        case modem::SmsAction::Stop:
            endHeating(true);
            snprintf(reply, sizeof(reply), "HehkuBus: Heating STOPPED");
            _sms.sendSms(sender, reply);
            _ha.pushTelemetry(collectTelemetry("sms"));
            return;

        case modem::SmsAction::Status: {
            const ha::Telemetry t = collectTelemetry("sms");
            const char* fw = (_cfg.fwVersion != nullptr) ? _cfg.fwVersion : "";
            if (t.hasCoolant) {
                snprintf(reply, sizeof(reply),
                         "HehkuBus %s: HEAT=%s Coolant=%dC Batt=%.1fV State=%s",
                         fw,
                         _heatingActive ? "ON" : "OFF",
                         static_cast<int>(t.coolantTempC),
                         t.batteryMv / 1000.0,
                         wbus::operatingStateName(t.opState));
            } else {
                char health[72] = {0};
                _sms.queryQuickHealth(health, sizeof(health));
                snprintf(reply, sizeof(reply),
                         "HehkuBus %s: HEAT=%s WBus=offline | %s",
                         fw,
                         _heatingActive ? "ON" : "OFF",
                         health);
            }
            break;
        }

        case modem::SmsAction::Ping: {
            char health[80] = {0};
            _sms.queryQuickHealth(health, sizeof(health));
            snprintf(reply, sizeof(reply), "HehkuBus %s OK! %s",
                     (_cfg.fwVersion != nullptr) ? _cfg.fwVersion : "",
                     health);
            break;
        }

        case modem::SmsAction::Sync:
            pollHaAndAct("sms", nowMs);
            snprintf(reply, sizeof(reply), "HehkuBus HA synced! HEAT=%s",
                     _heatingActive ? "ON" : "OFF");
            break;

        case modem::SmsAction::Help:
            snprintf(reply, sizeof(reply),
                     "HehkuBus: 1/ON [min]=Start | 0/OFF=Stop | S=Status | P=Ping | HA=Sync | ?=Help");
            break;

        default:
            snprintf(reply, sizeof(reply),
                     "Unknown cmd. Text ? for help (1/ON, 0/OFF, S, P, HA)");
            break;
    }

    _sms.sendSms(sender, reply);
}

void HeaterController::tick(uint32_t nowMs) {
    if (!_heatingActive) {
        return;
    }

    // 1. Auto-stop when requested duration elapses (adopted external sessions stop monitoring without forcing stop)
    if ((nowMs - _heatStartMs) >= (static_cast<uint32_t>(_targetMinutes) * 60000UL)) {
        endHeating(!_externalSession);
        _ha.pushTelemetry(collectTelemetry("timer_done"));
        return;
    }

    // 2. Periodic Home Assistant poll (POST telemetry + GET stop command) while heating
    if ((nowMs - _lastHaPollMs) >= _cfg.haActivePollMs) {
        _lastHaPollMs = nowMs;
        pollHaAndAct("active", nowMs);
        if (!_heatingActive) {
            return;
        }
    }

    // 3. Periodic W-Bus health check BEFORE keep-alive (never override an external stop!)
    if ((nowMs - _lastKeepAliveMs) >= _cfg.keepAliveIntervalMs) {
        _lastKeepAliveMs = nowMs;

        uint8_t st = 0;
        const bool pastGrace = _externalSession || ((nowMs - _heatStartMs) >= _cfg.extStopGraceMs);
        if (pastGrace && _wbus.readOpState(&st)) {
            if (ha::isHeaterStoppedOrFault(st)) {
                ++_consecutiveStopReads;
                if (_consecutiveStopReads >= 2) {
                    endHeating(false);
                    _ha.pushTelemetry(collectTelemetry("ext_stop"));
                    return;
                }
            } else {
                _consecutiveStopReads = 0;
            }
        }

        if (!_externalSession) {
            _wbus.sendKeepAlive();
        }
    }
}

}  // namespace ctrl
