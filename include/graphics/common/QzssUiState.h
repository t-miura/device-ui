#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

enum class QzssM10ResetUiStatus : uint8_t { Idle, Searching, Complete, NotFound, ResetFailed, Unavailable, TimedOut };

struct QzssSettingsUiState {
    bool receptionEnabled = false;
    bool forwardingEnabled = false;
    bool wakeOnMessageEnabled = false;
    bool compactDisplayEnabled = true;
};

struct QzssReceptionUiState {
    bool m10Detected = false;
    bool hasSatelliteReport = false;
    uint8_t satelliteCount = 0;
    bool hasCapturedSatellite = false;
    uint8_t capturedSatelliteId = 0;
    uint8_t capturedAgeSeconds = 0;
};

struct QzssSatelliteUiState {
    uint8_t cno = 0;
    uint8_t messageType = 0;
    uint32_t lastL1SAgeSeconds = 0;
    bool hasL1S = false;
};

struct QzssSettingsUiCallbacks {
    void *context = nullptr;
    QzssSettingsUiState (*read)(void *) = nullptr;
    bool (*save)(void *, const QzssSettingsUiState &) = nullptr;
    std::string (*formatMessageForDisplay)(void *, std::string_view) = nullptr;
    bool (*mergeMessagePart)(void *, std::vector<std::string> &, std::string_view, std::string &) = nullptr;
    bool (*isDisplayChannel)(void *, uint8_t) = nullptr;
    void (*setReceptionEnabled)(void *, bool) = nullptr;
    QzssReceptionUiState (*readReceptionStatus)(void *) = nullptr;
    uint8_t (*satelliteIdForNode)(void *, uint32_t) = nullptr;
    bool (*readSatelliteStatus)(void *, uint8_t, QzssSatelliteUiState &) = nullptr;
    bool (*requestM10Reset)(void *) = nullptr;
    QzssM10ResetUiStatus (*readM10ResetStatus)(void *, uint32_t *) = nullptr;
};
