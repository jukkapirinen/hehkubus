#pragma once

#include <stddef.h>
#include <stdint.h>

namespace modem {

enum class SmsAction : uint8_t {
    Unknown = 0,
    Start,
    Stop,
    Status,
    Ping,
    Sync,
    Help,
};

struct SmsCommand {
    SmsAction action = SmsAction::Unknown;
    uint8_t durationMin = 30;
};

// Parse an SMS body (case-insensitive) including short shortcuts:
//   Start:  START, ON, 1, H, L  (optional minutes, e.g. "1 20", "on 45")
//   Stop:   STOP, OFF, 0, X
//   Status: STATUS, ST, S, INFO
//   Ping:   PING, P
//   Sync:   HA, SYNC
//   Help:   HELP, ?
SmsCommand parseSmsCommand(const char* body, uint8_t defaultDurationMin = 30);

// Extract only ASCII digits from a phone number string into outBuf.
// Returns number of digits written (excluding null terminator).
size_t extractDigits(const char* input, char* outBuf, size_t outBufCap);

// Compare two phone numbers ignoring formatting (+, spaces, dashes) and
// optional country code (matches if the last 9 digits match, or exact match
// for shorter test numbers >= 6 digits).
bool phoneNumbersMatch(const char* a, const char* b);

// Parse caller number from a +CLIP: "+358501234567",145,... line.
// Returns true if a number was extracted into outNum.
bool parseClipNumber(const char* line, char* outNum, size_t outNumCap);

// Parse sender number from a +CMT: "+358501234567","","26/12/19,..." line.
// Returns true if a number was extracted into outNum.
bool parseCmtSender(const char* line, char* outNum, size_t outNumCap);

}  // namespace modem
