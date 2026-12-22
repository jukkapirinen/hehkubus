#pragma once

#include <stddef.h>
#include <stdint.h>

namespace ota {

struct Manifest {
    bool valid = false;
    char version[32] = {0};
    char url[256] = {0};
    char sha256[65] = {0};
};

// Parse an OTA channel manifest JSON:
//   {"version":"0.4.1","url":"https://.../firmware.bin","sha256":"<64 hex chars>"}
// sha256 is optional (empty if omitted), version and url are required.
bool parseManifestJson(const char* json, Manifest& out);

// Returns true if candidateVersion differs from currentVersion and is non-empty.
bool isUpdateAvailable(const char* currentVersion, const char* candidateVersion);

// Validate that a channel name is strictly "main" or "test".
bool isValidChannel(const char* channel);

// Build manifest URL from base URL + channel + target board:
//   <baseUrl>/manifest-<channel>-<board>.json
size_t buildManifestUrl(const char* baseUrl,
                        const char* channel,
                        const char* board,
                        char* outBuf,
                        size_t outBufCap);

}  // namespace ota
