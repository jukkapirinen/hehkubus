#include "ota_proto.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace ota {

static const char* findJsonVal(const char* json, const char* key) {
    if (json == nullptr || key == nullptr) {
        return nullptr;
    }
    char pat[40];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char* p = strstr(json, pat);
    if (p == nullptr) {
        return nullptr;
    }
    p += strlen(pat);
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

static bool extractJsonStr(const char* val, char* out, size_t outCap) {
    if (val == nullptr || *val != '"' || out == nullptr || outCap == 0) {
        return false;
    }
    ++val;
    size_t i = 0;
    while (val[i] != '\0' && val[i] != '"' && i + 1 < outCap) {
        out[i] = val[i];
        ++i;
    }
    out[i] = '\0';
    return val[i] == '"' && i > 0;
}

bool parseManifestJson(const char* json, Manifest& out) {
    out = Manifest{};
    if (json == nullptr) {
        return false;
    }

    if (!extractJsonStr(findJsonVal(json, "version"), out.version, sizeof(out.version))) {
        return false;
    }
    if (!extractJsonStr(findJsonVal(json, "url"), out.url, sizeof(out.url))) {
        return false;
    }

    // Optional 64-char hex SHA-256 checksum
    char sha[80] = {0};
    if (extractJsonStr(findJsonVal(json, "sha256"), sha, sizeof(sha))) {
        if (strlen(sha) == 64) {
            bool hexOk = true;
            for (size_t i = 0; i < 64; ++i) {
                if (!isxdigit(static_cast<unsigned char>(sha[i]))) {
                    hexOk = false;
                    break;
                }
                out.sha256[i] = static_cast<char>(tolower(static_cast<unsigned char>(sha[i])));
            }
            out.sha256[64] = '\0';
            if (!hexOk) {
                out.sha256[0] = '\0';
            }
        }
    }

    out.valid = true;
    return true;
}

bool isUpdateAvailable(const char* currentVersion, const char* candidateVersion) {
    if (candidateVersion == nullptr || candidateVersion[0] == '\0') {
        return false;
    }
    if (currentVersion == nullptr || currentVersion[0] == '\0') {
        return true;
    }
    return strcmp(currentVersion, candidateVersion) != 0;
}

bool isValidChannel(const char* channel) {
    if (channel == nullptr) {
        return false;
    }
    return strcmp(channel, "main") == 0 || strcmp(channel, "test") == 0;
}

size_t buildManifestUrl(const char* baseUrl,
                        const char* channel,
                        const char* board,
                        char* outBuf,
                        size_t outBufCap) {
    if (baseUrl == nullptr || baseUrl[0] == '\0' || outBuf == nullptr || outBufCap == 0) {
        return 0;
    }
    const char* ch = isValidChannel(channel) ? channel : "main";
    const char* brd = (board != nullptr && board[0] != '\0') ? board : "esp32-c3";

    size_t baseLen = strlen(baseUrl);
    while (baseLen > 0 && baseUrl[baseLen - 1] == '/') {
        --baseLen;
    }

    const int n = snprintf(outBuf,
                           outBufCap,
                           "%.*s/manifest-%s-%s.json",
                           static_cast<int>(baseLen),
                           baseUrl,
                           ch,
                           brd);
    if (n < 0) {
        outBuf[0] = '\0';
        return 0;
    }
    if (static_cast<size_t>(n) >= outBufCap) {
        return outBufCap - 1;
    }
    return static_cast<size_t>(n);
}

}  // namespace ota
