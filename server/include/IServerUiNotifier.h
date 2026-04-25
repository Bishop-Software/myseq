#pragma once

#include <string>

/// Server status snapshot for UI updates.
/// Only populated fields are applied by the notifier; use clearZoneAndName to
/// explicitly blank those controls rather than leaving them unchanged.
struct ServerStatusSnapshot
{
    std::string patchDate;
    std::string statusText;
    std::string zone;
    std::string characterName;
    std::string primaryAddress;
    bool clearZoneAndName = false; // Explicitly blank zone + name controls
    int port = 0;
    int npcCount = -1;     // -1 = not set
    int pcCount = -1;
    int corpseCount = -1;
    int itemCount = -1;
    // Hex-string offset addresses — empty = not set
    std::string spawnListAddr;
    std::string selfAddr;
    std::string targetAddr;
    std::string zoneNameAddr;
    std::string groundAddr;
    std::string worldAddr;
};

/// Server connection event for state changes
struct ServerConnectionEvent
{
    bool connected = false;
    bool listening = false;
    bool paused = false;
    bool error = false;
    std::string errorMessage;
};

/// Pure-virtual interface for server UI notifications
/// Allows server logic to be independent of the presentation layer
class IServerUiNotifier
{
public:
    virtual ~IServerUiNotifier() = default;

    /// Called when server status changes (offsets, counts, zone, etc.)
    virtual void OnStatusUpdate(const ServerStatusSnapshot& snapshot) = 0;

    /// Called when an informational message should be shown
    virtual void OnInfo(const std::string& title, const std::string& message) = 0;

    /// Called when an error occurs
    virtual void OnError(const std::string& title, const std::string& message) = 0;

    /// Called when connection state changes (listening, connected, paused, error, etc.)
    virtual void OnConnectionStateChanged(const ServerConnectionEvent& evt) = 0;

    /// Called to append a timestamped line to the event log
    virtual void OnLogEvent(const std::string& message) = 0;
};

