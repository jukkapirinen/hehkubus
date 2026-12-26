#pragma once

#include <stdint.h>

#include "ha_proto.h"
#include "modem_proto.h"

namespace ctrl {

struct Config {
    uint32_t keepAliveIntervalMs = 10000;
    uint32_t haActivePollMs = 60000;
    uint32_t extStopGraceMs = 15000;
    uint8_t defaultHeatMin = 30;
    uint32_t defaultSleepSec = 3600;
    const char* fwVersion = "dev";
};

class IWbus {
public:
    virtual ~IWbus() = default;
    virtual void setTransceiverActive(bool active) = 0;
    virtual void sendWakeBreak() = 0;
    virtual bool startParkingHeat(uint8_t minutes) = 0;
    virtual bool stopHeater() = 0;
    virtual bool sendKeepAlive() = 0;
    virtual bool readBasicSensors(int16_t* outCoolantC, uint16_t* outBattMv, bool* outFlame) = 0;
    virtual bool readOpState(uint8_t* outOpState) = 0;
    virtual bool readErrors(uint8_t* outCount,
                            uint8_t* outLatestCode,
                            uint8_t* outCodes = nullptr,
                            uint8_t maxCodes = 0,
                            uint8_t* outCodesLen = nullptr) {
        (void)outCount;
        (void)outLatestCode;
        (void)outCodes;
        (void)maxCodes;
        (void)outCodesLen;
        return false;
    }
};

class IHaClient {
public:
    virtual ~IHaClient() = default;
    virtual bool pollHomeAssistant(const ha::Telemetry& t, ha::Reply& outReply) = 0;
    virtual bool pushTelemetry(const ha::Telemetry& t) = 0;
    virtual void onOtaRequested(const char* channel) { (void)channel; }
};

class ISmsReply {
public:
    virtual ~ISmsReply() = default;
    virtual bool sendSms(const char* phone, const char* msg) = 0;
    virtual void queryQuickHealth(char* outBuf, size_t outCap) = 0;
};

class IStatusLed {
public:
    virtual ~IStatusLed() = default;
    virtual void setHeatLed(bool on) = 0;
};

class HeaterController {
public:
    HeaterController(IWbus& wbus,
                     IHaClient& haClient,
                     ISmsReply& sms,
                     IStatusLed& led,
                     const Config& cfg = Config{});

    ha::Telemetry collectTelemetry(const char* wakeReason);

    void beginHeating(uint8_t minutes, uint32_t nowMs);
    void adoptExternalHeating(uint8_t minutes, uint32_t nowMs);
    void endHeating(bool sendStopFrame);

    static bool isHeaterAlreadyRunning(const ha::Telemetry& t);

    void pollHaAndAct(const char* wakeReason, uint32_t nowMs);
    void onWhitelistedCall(uint32_t nowMs);
    void onWhitelistedSms(const char* sender, const modem::SmsCommand& cmd, uint32_t nowMs);

    // Periodic tick called from loop() with monotonic millisecond clock
    void tick(uint32_t nowMs);

    bool isHeating() const { return _heatingActive; }
    bool isExternalSession() const { return _externalSession; }
    uint8_t targetMinutes() const { return _targetMinutes; }
    uint32_t nextSleepSec() const { return _nextSleepSec; }

private:
    IWbus& _wbus;
    IHaClient& _ha;
    ISmsReply& _sms;
    IStatusLed& _led;
    Config _cfg;

    bool _heatingActive = false;
    bool _externalSession = false;
    uint8_t _targetMinutes = 30;
    uint32_t _heatStartMs = 0;
    uint32_t _lastKeepAliveMs = 0;
    uint32_t _lastHaPollMs = 0;
    uint32_t _nextSleepSec = 3600;
    uint8_t _consecutiveStopReads = 0;
};

}  // namespace ctrl
