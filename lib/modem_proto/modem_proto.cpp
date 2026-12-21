#include "modem_proto.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace modem {

static bool tokenEqualsIgnoreCase(const char* token, size_t len, const char* word) {
    if (strlen(word) != len) {
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        if (tolower(static_cast<unsigned char>(token[i])) !=
            tolower(static_cast<unsigned char>(word[i]))) {
            return false;
        }
    }
    return true;
}

SmsCommand parseSmsCommand(const char* body, uint8_t defaultDurationMin) {
    SmsCommand res;
    res.durationMin = defaultDurationMin;
    if (body == nullptr) {
        return res;
    }
    while (*body != '\0' && isspace(static_cast<unsigned char>(*body))) {
        ++body;
    }
    if (*body == '\0') {
        return res;
    }

    // Extract first whitespace-delimited token
    const char* tokStart = body;
    while (*body != '\0' && !isspace(static_cast<unsigned char>(*body))) {
        ++body;
    }
    const size_t tokLen = static_cast<size_t>(body - tokStart);

    // Start shortcuts: START, ON, 1, H, L (optional duration in minutes)
    if (tokenEqualsIgnoreCase(tokStart, tokLen, "START") ||
        tokenEqualsIgnoreCase(tokStart, tokLen, "ON") ||
        tokenEqualsIgnoreCase(tokStart, tokLen, "1") ||
        tokenEqualsIgnoreCase(tokStart, tokLen, "H") ||
        tokenEqualsIgnoreCase(tokStart, tokLen, "L")) {
        res.action = SmsAction::Start;
        while (*body != '\0' && isspace(static_cast<unsigned char>(*body))) {
            ++body;
        }
        if (*body >= '0' && *body <= '9') {
            long mins = strtol(body, nullptr, 10);
            if (mins < 5) mins = 5;
            if (mins > 60) mins = 60;
            res.durationMin = static_cast<uint8_t>(mins);
        }
        return res;
    }

    // Stop shortcuts: STOP, OFF, 0, X
    if (tokenEqualsIgnoreCase(tokStart, tokLen, "STOP") ||
        tokenEqualsIgnoreCase(tokStart, tokLen, "OFF") ||
        tokenEqualsIgnoreCase(tokStart, tokLen, "0") ||
        tokenEqualsIgnoreCase(tokStart, tokLen, "X")) {
        res.action = SmsAction::Stop;
        return res;
    }

    // Status shortcuts: STATUS, ST, S, INFO
    if (tokenEqualsIgnoreCase(tokStart, tokLen, "STATUS") ||
        tokenEqualsIgnoreCase(tokStart, tokLen, "ST") ||
        tokenEqualsIgnoreCase(tokStart, tokLen, "S") ||
        tokenEqualsIgnoreCase(tokStart, tokLen, "INFO")) {
        res.action = SmsAction::Status;
        return res;
    }

    // Help shortcuts: HELP, ?
    if (tokenEqualsIgnoreCase(tokStart, tokLen, "HELP") ||
        tokenEqualsIgnoreCase(tokStart, tokLen, "?")) {
        res.action = SmsAction::Help;
        return res;
    }

    // Ping shortcuts: PING, P
    if (tokenEqualsIgnoreCase(tokStart, tokLen, "PING") ||
        tokenEqualsIgnoreCase(tokStart, tokLen, "P")) {
        res.action = SmsAction::Ping;
        return res;
    }

    // Home Assistant sync shortcuts: HA, SYNC
    if (tokenEqualsIgnoreCase(tokStart, tokLen, "HA") ||
        tokenEqualsIgnoreCase(tokStart, tokLen, "SYNC")) {
        res.action = SmsAction::Sync;
        return res;
    }

    return res;
}

size_t extractDigits(const char* input, char* outBuf, size_t outBufCap) {
    if (input == nullptr || outBuf == nullptr || outBufCap == 0) {
        return 0;
    }
    size_t n = 0;
    for (size_t i = 0; input[i] != '\0' && n + 1 < outBufCap; ++i) {
        if (input[i] >= '0' && input[i] <= '9') {
            outBuf[n++] = input[i];
        }
    }
    outBuf[n] = '\0';
    return n;
}

static bool singlePhoneMatch(const char* a, const char* b) {
    char da[32];
    char db[32];
    const size_t la = extractDigits(a, da, sizeof(da));
    const size_t lb = extractDigits(b, db, sizeof(db));

    if (la < 6 || lb < 6) {
        return false;
    }

    // Match the last 9 digits (covers e.g. +358501234567 vs 0501234567 vs 501234567)
    constexpr size_t SUFFIX_LEN = 9;
    if (la >= SUFFIX_LEN && lb >= SUFFIX_LEN) {
        return memcmp(&da[la - SUFFIX_LEN], &db[lb - SUFFIX_LEN], SUFFIX_LEN) == 0;
    }

    return (la == lb) && (memcmp(da, db, la) == 0);
}

bool phoneNumbersMatch(const char* caller, const char* allowedList) {
    if (caller == nullptr || allowedList == nullptr) {
        return false;
    }

    // Support comma- or semicolon-separated whitelist (e.g. "+358501234567,+358401234567")
    const char* p = allowedList;
    while (*p != '\0') {
        while (*p == ',' || *p == ';' || *p == ' ' || *p == '\t') {
            ++p;
        }
        if (*p == '\0') {
            break;
        }
        const char* start = p;
        while (*p != '\0' && *p != ',' && *p != ';') {
            ++p;
        }
        char entry[40] = {0};
        size_t len = static_cast<size_t>(p - start);
        if (len >= sizeof(entry)) {
            len = sizeof(entry) - 1;
        }
        memcpy(entry, start, len);
        entry[len] = '\0';

        if (singlePhoneMatch(caller, entry)) {
            return true;
        }
    }
    return false;
}

static bool extractFirstQuoted(const char* line, char* outBuf, size_t outBufCap) {
    if (line == nullptr || outBuf == nullptr || outBufCap == 0) {
        return false;
    }
    const char* q1 = strchr(line, '"');
    if (q1 == nullptr) {
        return false;
    }
    const char* q2 = strchr(q1 + 1, '"');
    if (q2 == nullptr || q2 == q1 + 1) {
        return false;
    }
    const size_t len = static_cast<size_t>(q2 - (q1 + 1));
    if (len + 1 > outBufCap) {
        return false;
    }
    memcpy(outBuf, q1 + 1, len);
    outBuf[len] = '\0';
    return true;
}

bool parseClipNumber(const char* line, char* outNum, size_t outNumCap) {
    if (line == nullptr || strncmp(line, "+CLIP:", 6) != 0) {
        return false;
    }
    return extractFirstQuoted(line + 6, outNum, outNumCap);
}

bool parseCmtSender(const char* line, char* outNum, size_t outNumCap) {
    if (line == nullptr || strncmp(line, "+CMT:", 5) != 0) {
        return false;
    }
    return extractFirstQuoted(line + 5, outNum, outNumCap);
}

}  // namespace modem
