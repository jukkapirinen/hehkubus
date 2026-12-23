#include "ha_proto.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace ha {

size_t buildTelemetryJson(const Telemetry& t, char* outBuf, size_t outBufCap) {
    if (outBuf == nullptr || outBufCap == 0) {
        return 0;
    }

    const char* net = (t.netType != nullptr) ? t.netType : "none";
    const char* wake = (t.wakeReason != nullptr) ? t.wakeReason : "boot";
    const char* fw = (t.fwVersion != nullptr) ? t.fwVersion : "";

    char coolantBuf[16];
    if (t.hasCoolant) {
        snprintf(coolantBuf, sizeof(coolantBuf), "%d", static_cast<int>(t.coolantTempC));
    } else {
        snprintf(coolantBuf, sizeof(coolantBuf), "null");
    }

    char errBuf[96];
    if (t.hasErrors) {
        int pos = snprintf(errBuf, sizeof(errBuf), ",\"err_code\":%u,\"err_count\":%u",
                           static_cast<unsigned>(t.errCode),
                           static_cast<unsigned>(t.errCount));
        if (pos > 0 && static_cast<size_t>(pos) < sizeof(errBuf) && t.errCodesLen > 0) {
            const uint8_t count = (t.errCodesLen <= Telemetry::MAX_ERR_CODES)
                                      ? t.errCodesLen
                                      : Telemetry::MAX_ERR_CODES;
            pos += snprintf(errBuf + pos, sizeof(errBuf) - static_cast<size_t>(pos), ",\"err_codes\":[");
            for (uint8_t i = 0; i < count && static_cast<size_t>(pos) < sizeof(errBuf); ++i) {
                pos += snprintf(errBuf + pos, sizeof(errBuf) - static_cast<size_t>(pos),
                                "%s%u", (i > 0) ? "," : "", static_cast<unsigned>(t.errCodes[i]));
            }
            if (static_cast<size_t>(pos) < sizeof(errBuf)) {
                snprintf(errBuf + pos, sizeof(errBuf) - static_cast<size_t>(pos), "]");
            }
        }
    } else {
        errBuf[0] = '\0';
    }

    const int n = snprintf(
        outBuf,
        outBufCap,
        "{\"battery_v\":%.2f,\"coolant_c\":%s,\"flame\":%s,\"heating\":%s,"
        "\"op_state\":%u%s,\"rssi\":%d,\"net\":\"%s\",\"wake\":\"%s\",\"fw\":\"%s\"}",
        t.batteryMv / 1000.0,
        coolantBuf,
        t.flame ? "true" : "false",
        t.heatingActive ? "true" : "false",
        static_cast<unsigned>(t.opState),
        errBuf,
        static_cast<int>(t.rssi),
        net,
        wake,
        fw);

    if (n < 0) {
        outBuf[0] = '\0';
        return 0;
    }
    if (static_cast<size_t>(n) >= outBufCap) {
        return outBufCap - 1;
    }
    return static_cast<size_t>(n);
}

size_t buildHaStateJson(const Telemetry& t, char* outBuf, size_t outBufCap) {
    if (outBuf == nullptr || outBufCap == 0) {
        return 0;
    }

    char attrs[320];
    buildTelemetryJson(t, attrs, sizeof(attrs));
    const char* stateStr = t.heatingActive ? "heating" : "idle";

    const int n = snprintf(
        outBuf,
        outBufCap,
        "{\"state\":\"%s\",\"attributes\":%s}",
        stateStr,
        attrs);

    if (n < 0) {
        outBuf[0] = '\0';
        return 0;
    }
    if (static_cast<size_t>(n) >= outBufCap) {
        return outBufCap - 1;
    }
    return static_cast<size_t>(n);
}

static const char* findJsonKeyValue(const char* json, const char* key) {
    if (json == nullptr || key == nullptr) {
        return nullptr;
    }
    char pattern[40];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char* p = strstr(json, pattern);
    if (p == nullptr) {
        return nullptr;
    }
    p += strlen(pattern);
    while (*p != '\0' && isspace(static_cast<unsigned char>(*p))) {
        ++p;
    }
    if (*p != ':') {
        return nullptr;
    }
    ++p;
    while (*p != '\0' && isspace(static_cast<unsigned char>(*p))) {
        ++p;
    }
    return p;
}

static bool extractJsonString(const char* valStart, char* out, size_t outCap) {
    if (valStart == nullptr || *valStart != '"' || out == nullptr || outCap == 0) {
        return false;
    }
    ++valStart;
    size_t i = 0;
    while (valStart[i] != '\0' && valStart[i] != '"' && i + 1 < outCap) {
        out[i] = valStart[i];
        ++i;
    }
    out[i] = '\0';
    return valStart[i] == '"';
}

static bool extractJsonInt(const char* valStart, long* outVal) {
    if (valStart == nullptr || outVal == nullptr) {
        return false;
    }
    if (*valStart != '-' && (*valStart < '0' || *valStart > '9')) {
        return false;
    }
    char* endPtr = nullptr;
    const long v = strtol(valStart, &endPtr, 10);
    if (endPtr == valStart) {
        return false;
    }
    *outVal = v;
    return true;
}

static bool equalsIgnoreCase(const char* a, const char* b) {
    while (*a != '\0' && *b != '\0') {
        if (tolower(static_cast<unsigned char>(*a)) != tolower(static_cast<unsigned char>(*b))) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

Reply parseReplyJson(const char* json, uint8_t defaultDurationMin, uint32_t defaultSleepSec) {
    Reply r;
    r.durationMin = defaultDurationMin;
    r.sleepSec = defaultSleepSec;

    if (json == nullptr || strchr(json, '{') == nullptr || strchr(json, '}') == nullptr) {
        return r;
    }

    const char* cmdVal = findJsonKeyValue(json, "cmd");
    if (cmdVal == nullptr) {
        return r;
    }

    char cmdStr[24];
    if (!extractJsonString(cmdVal, cmdStr, sizeof(cmdStr))) {
        return r;
    }

    if (equalsIgnoreCase(cmdStr, "start")) {
        r.cmd = Command::Start;
    } else if (equalsIgnoreCase(cmdStr, "stop")) {
        r.cmd = Command::Stop;
    } else if (equalsIgnoreCase(cmdStr, "ota")) {
        r.cmd = Command::Ota;
    } else if (equalsIgnoreCase(cmdStr, "none") || equalsIgnoreCase(cmdStr, "idle")) {
        r.cmd = Command::None;
    } else {
        return r;
    }

    char chStr[16] = {0};
    if (extractJsonString(findJsonKeyValue(json, "ota_channel"), chStr, sizeof(chStr))) {
        if (equalsIgnoreCase(chStr, "test")) {
            snprintf(r.otaChannel, sizeof(r.otaChannel), "test");
        } else if (equalsIgnoreCase(chStr, "main") || equalsIgnoreCase(chStr, "prod")) {
            snprintf(r.otaChannel, sizeof(r.otaChannel), "main");
        }
    }

    long dur = 0;
    if (extractJsonInt(findJsonKeyValue(json, "duration"), &dur)) {
        if (dur < 5) dur = 5;
        if (dur > 60) dur = 60;
        r.durationMin = static_cast<uint8_t>(dur);
    }

    long slp = 0;
    if (extractJsonInt(findJsonKeyValue(json, "sleep_sec"), &slp)) {
        if (slp < 60) slp = 60;
        if (slp > 7200) slp = 7200;  // Cap at 2h for cold-weather RTC drift protection
        r.sleepSec = static_cast<uint32_t>(slp);
    }

    r.valid = true;
    return r;
}

bool isHeaterStoppedOrFault(uint8_t opState) {
    // 0x00 = Off, 0x01 = Off/Standby, 0x04 = Cool down, 0x13 = Lockout/Fault, 0x14 = Undervoltage
    return opState == 0x00 || opState == 0x01 || opState == 0x04 ||
           opState == 0x13 || opState == 0x14;
}

}  // namespace ha
