#include "stdafx.h"
#include "ServerSessionRunner.h"
#include "MySEQ.server.h"
#include <iostream>

ServerSessionRunner::ServerSessionRunner(MySEQServerAppContext* appContext)
    : m_appContext(appContext),
    m_state(SessionState::Idle),
    m_mode(SessionMode::Interactive),
    m_lastError(""),
    m_shouldStop(false)
{
}

bool ServerSessionRunner::Start(SessionMode mode)
{
    if (m_state != SessionState::Idle)
    {
        m_lastError = "Session already running or in error state";
        return false;
    }

    m_mode = mode;

    // Transition to Starting
    if (!TransitionTo(SessionState::Starting))
    {
        m_lastError = "Failed to enter Starting state";
        return false;
    }

    // Step 1: Enable debug privileges (allows memory reading)
    if (!InitializeMemReader())
    {
        m_lastError = "Failed to enable debug privileges";
        TransitionTo(SessionState::Error);
        return false;
    }

    // Step 2: Load INI and configuration
    if (!LoadConfiguration())
    {
        m_lastError = "Failed to load configuration";
        TransitionTo(SessionState::Error);
        return false;
    }

    // Step 3: Initialize network server
    if (!InitializeNetworkServer())
    {
        m_lastError = "Failed to initialize network server";
        TransitionTo(SessionState::Error);
        return false;
    }

    // Step 4: Open listener socket
    if (!OpenListenerSocket())
    {
        m_lastError = "Failed to open listener socket";
        TransitionTo(SessionState::Error);
        return false;
    }

    // Transition to Listening
    if (!TransitionTo(SessionState::Listening))
    {
        m_lastError = "Failed to enter Listening state";
        return false;
    }

    m_shouldStop = false;
    return true;
}

bool ServerSessionRunner::Stop()
{
    if (m_state == SessionState::Idle || m_state == SessionState::Error)
    {
        return true; // Already stopped or never started
    }

    m_shouldStop = true;

    // Gracefully close connections
    CloseClientSocket();
    CloseListenerSocket();

    // Transition to Idle
    TransitionTo(SessionState::Idle);

    return true;
}

bool ServerSessionRunner::Pause()
{
    if (m_mode != SessionMode::WindowsService)
    {
        m_lastError = "Pause only supported in service mode";
        return false;
    }

    if (m_state != SessionState::Connected && m_state != SessionState::Listening)
    {
        m_lastError = "Can only pause when connected or listening";
        return false;
    }

    TransitionTo(SessionState::Paused);
    return true;
}

bool ServerSessionRunner::Resume()
{
    if (m_mode != SessionMode::WindowsService)
    {
        m_lastError = "Resume only supported in service mode";
        return false;
    }

    if (m_state != SessionState::Paused)
    {
        m_lastError = "Session is not paused";
        return false;
    }

    TransitionTo(SessionState::Listening);
    return true;
}

void ServerSessionRunner::RunMainLoop()
{
    switch (m_mode)
    {
    case SessionMode::WindowsService:
        RunServiceLoop();
        break;

    case SessionMode::Interactive:
        RunInteractiveLoop();
        break;

    case SessionMode::Console:
        RunConsoleLoop();
        break;

    case SessionMode::Debug:
        RunDebugLoop();
        break;
    }

    // Cleanup on exit
    CloseAllResources();
}

bool ServerSessionRunner::TransitionTo(SessionState newState)
{
    // Validate state transitions
    if (m_state == newState)
        return true; // Already in target state

    SessionState oldState = m_state;

    // Check valid transitions
    bool valid = false;
    switch (m_state)
    {
    case SessionState::Idle:
        valid = (newState == SessionState::Starting || newState == SessionState::Error);
        break;
    case SessionState::Starting:
        valid = (newState == SessionState::Listening || newState == SessionState::Error);
        break;
    case SessionState::Listening:
        valid = (newState == SessionState::Connected || newState == SessionState::Stopping ||
                 newState == SessionState::Error || newState == SessionState::Paused);
        break;
    case SessionState::Connected:
        valid = (newState == SessionState::Listening || newState == SessionState::Stopping ||
                 newState == SessionState::Error || newState == SessionState::Paused);
        break;
    case SessionState::Paused:
        valid = (newState == SessionState::Listening || newState == SessionState::Stopping ||
                 newState == SessionState::Error);
        break;
    case SessionState::Stopping:
        valid = (newState == SessionState::Idle || newState == SessionState::Error);
        break;
    case SessionState::Error:
        valid = (newState == SessionState::Idle || newState == SessionState::Starting);
        break;
    }

    if (!valid)
    {
        m_lastError = "Invalid state transition";
        return false;
    }

    m_state = newState;
    NotifyStateChange(oldState, newState);

    return true;
}

bool ServerSessionRunner::InitializeMemReader()
{
    m_appContext->memReader.enableDebugPrivileges();
    return true;
}

bool ServerSessionRunner::LoadConfiguration()
{
    auto result = m_appContext->serverLogic.loadIniAndConfig();
    if (!result.success)
    {
        m_lastError = result.errorMessage;
        return false;
    }
    return true;
}

bool ServerSessionRunner::InitializeNetworkServer()
{
    m_appContext->netServer.init(&m_appContext->iniReader);
    return true;
}

bool ServerSessionRunner::OpenListenerSocket()
{
    // For service mode, pass true; for interactive, pass false
    bool blockingMode = (m_mode == SessionMode::WindowsService);
    return m_appContext->netServer.openListenerSocket(blockingMode);
}

bool ServerSessionRunner::OpenClientSocket()
{
    // Only called in service reconnect loop
    m_appContext->netServer.openClientSocket();
    return true;
}

void ServerSessionRunner::CloseClientSocket()
{
    m_appContext->netServer.closeClientSocket();
}

void ServerSessionRunner::CloseListenerSocket()
{
    m_appContext->netServer.closeListenerSocket();
}

void ServerSessionRunner::CloseAllResources()
{
    CloseClientSocket();
    CloseListenerSocket();

    if (m_mode != SessionMode::Debug)
    {
        WSACleanup();
    }
}

void ServerSessionRunner::HandleClientDisconnected()
{
    // Client disconnected; notify UI and transition back to listening
    m_appContext->serverLogic.onClientDisconnected();

    if (m_state == SessionState::Connected)
    {
        TransitionTo(SessionState::Listening);
    }
}

void ServerSessionRunner::NotifyStateChange(SessionState oldState, SessionState newState)
{
    // Delegate to UI notifier if available
    if (m_appContext->uiNotifier)
    {
        ServerConnectionEvent evt;
        evt.connected = (newState == SessionState::Connected);
        evt.listening = (newState == SessionState::Listening);
        evt.paused = (newState == SessionState::Paused);
        evt.error = (newState == SessionState::Error);
        evt.errorMessage = m_lastError;

        m_appContext->uiNotifier->OnConnectionStateChanged(evt);
    }
}

void ServerSessionRunner::RunServiceLoop()
{
    // Service mode: loop on listener socket reconnects
    // This mirrors the original ServiceMain logic

    while (!m_shouldStop && m_state != SessionState::Error)
    {
        if (m_state == SessionState::Paused)
        {
            Sleep(100);
            continue;
        }

        if (m_state == SessionState::Listening)
        {
            // Wait for a client connection
            OpenClientSocket();

            if (m_appContext->memReader.openFirstProcess("eqgame"))
            {
                TransitionTo(SessionState::Connected);

                // Data receive loop (blocks until disconnect)
                m_appContext->netServer.enterReceiveLoop(&m_appContext->memReader);

                HandleClientDisconnected();
            }

            CloseClientSocket();
        }

        // Brief sleep before attempting reconnect
        Sleep(3000);
    }
}

void ServerSessionRunner::RunInteractiveLoop()
{
    // Interactive mode: Windows message loop
    // This mirrors the original _tWinMain logic
    // NOTE: This method is called from _tWinMain, so message dispatch
    //       should be handled there. This is mainly for bookkeeping.

    while (!m_shouldStop && m_state != SessionState::Error)
    {
        Sleep(10); // Yield to main message loop
    }
}

void ServerSessionRunner::RunConsoleLoop()
{
    // Console mode: event loop without GUI
    while (!m_shouldStop && m_state != SessionState::Error)
    {
        if (m_state == SessionState::Listening)
        {
            OpenClientSocket();

            if (m_appContext->memReader.openFirstProcess("eqgame"))
            {
                TransitionTo(SessionState::Connected);

                std::cout <<"Client connected. Processing data..." << std::endl;
                m_appContext->netServer.enterReceiveLoop(&m_appContext->memReader);

                HandleClientDisconnected();

                std::cout <<"Client disconnected. Listening for new connections..." << std::endl;
            }

            CloseClientSocket();
        }

        Sleep(100);
    }
}

void ServerSessionRunner::RunDebugLoop()
{
    // Debug mode: handled separately via DoDebugLoop thread
    // This is a placeholder; actual debug loop runs in a separate thread
    std::cout <<"Debug loop running..." << std::endl;
    m_appContext->debugger.enterDebugLoop(&m_appContext->memReader, &m_appContext->iniReader);
}


