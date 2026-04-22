#pragma once

#include <string>
#include <optional>

/// Server status snapshot for UI updates
struct ServerStatusSnapshot
{
    std::string patchDate;
    std::string statusText;
    std::string zone;
    std::string characterName;
    std::string primaryAddress;
    int port = 0;
    int npcCount = 0;
    int pcCount = 0;
    int corpseCount = 0;
    int itemCount = 0;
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
};

