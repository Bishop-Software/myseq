#pragma once

#include <string>

// Forward declarations
struct MySEQServerAppContext;
class IServerUiNotifier;

/// Session state enumeration
enum class SessionState
{
    Idle,              // Not running
    Starting,          // Initializing resources
    Listening,         // Listener socket open, waiting for client
    Connected,         // Client connected, data flow active
    Stopping,          // Graceful shutdown in progress
    Error,             // Unrecoverable error occurred
    Paused             // Service paused (Windows service only)
};

/// Session mode enumeration
enum class SessionMode
{
    Interactive,       // GUI mode
    Console,           // Headless console output
    WindowsService,    // Windows service background
    Debug              // Debug command-line loop
};

/// Encapsulates server session lifecycle management
/// Unifies logic currently split across _tWinMain, ServiceMain, and dialog handlers
class ServerSessionRunner
{
public:
    explicit ServerSessionRunner(MySEQServerAppContext* appContext);
    ~ServerSessionRunner() = default;

    // Lifecycle control
    /// Start the session in the specified mode
    bool Start(SessionMode mode);

    /// Stop the session gracefully
    bool Stop();

    /// Pause the session (service mode only)
    bool Pause();

    /// Resume the session (service mode only)
    bool Resume();

    /// Main event loop (blocks until Stop() or error)
    /// For interactive mode: processes Win32 messages and socket events
    /// For service mode: loops on listener/client socket connections
    void RunMainLoop();

    // State queries
    SessionState GetCurrentState() const { return m_state; }
    SessionMode GetCurrentMode() const { return m_mode; }
    bool IsRunning() const { return m_state == SessionState::Connected || m_state == SessionState::Listening; }

    // Error handling
    std::string GetLastError() const { return m_lastError; }

private:
    // State machine transitions
    bool TransitionTo(SessionState newState);

    // Startup steps (common)
    bool InitializeMemReader();
    bool LoadConfiguration();
    bool InitializeNetworkServer();

    // Startup steps (socket)
    bool OpenListenerSocket();
    bool OpenClientSocket();

    // Shutdown steps
    void CloseClientSocket();
    void CloseListenerSocket();
    void CloseAllResources();

    // Service mode loop
    void RunServiceLoop();

    // Interactive mode loop
    void RunInteractiveLoop();

    // Debug mode loop
    void RunDebugLoop();

    // Console mode loop
    void RunConsoleLoop();

    // Helper: reconnection strategy after client disconnect
    void HandleClientDisconnected();

    // Helper: notify UI of state change
    void NotifyStateChange(SessionState oldState, SessionState newState);

    // Member variables
    MySEQServerAppContext* m_appContext;
    SessionState m_state;
    SessionMode m_mode;
    std::string m_lastError;
    bool m_shouldStop;
};

