#pragma once

#include "IServerUiNotifier.h"
#include <iostream>

/// UI notifier for headless/service/console modes with optional logging
/// Discards all UI notifications, optionally logging to stdout/stderr
class LoggingServerUiNotifier : public IServerUiNotifier
{
public:
    explicit LoggingServerUiNotifier(bool logToStdout = false)
        : m_logToStdout(logToStdout)
    {
    }

    ~LoggingServerUiNotifier() override = default;

    void OnStatusUpdate(const ServerStatusSnapshot& snapshot) override
    {
        if (m_logToStdout)
        {
            if (!snapshot.zone.empty())
                std::cout << "[Zone] " << snapshot.zone << std::endl;
            if (!snapshot.characterName.empty())
                std::cout << "[Char] " << snapshot.characterName << std::endl;
            if (snapshot.npcCount >= 0 || snapshot.pcCount >= 0)
                std::cout << "[Counts] NPCs=" << snapshot.npcCount << " PCs=" << snapshot.pcCount << std::endl;
        }
    }

    void OnInfo(const std::string& title, const std::string& message) override
    {
        if (m_logToStdout)
        {
            std::cout << "[INFO] " << title << ": " << message << std::endl;
        }
    }

    void OnError(const std::string& title, const std::string& message) override
    {
        if (m_logToStdout)
        {
            std::cerr << "[ERROR] " << title << ": " << message << std::endl;
        }
    }

    void OnConnectionStateChanged(const ServerConnectionEvent& evt) override
    {
        if (m_logToStdout)
        {
            if (evt.error)
                std::cerr << "[ERROR] " << evt.errorMessage << std::endl;
            else if (evt.connected)
                std::cout << "[STATE] Connected" << std::endl;
            else if (evt.listening)
                std::cout << "[STATE] Listening" << std::endl;
            else if (evt.paused)
                std::cout << "[STATE] Paused" << std::endl;
        }
    }

    void OnLogEvent(const std::string& message) override
    {
        if (m_logToStdout)
            std::cout << "[LOG] " << message << std::endl;
    }

private:
    bool m_logToStdout;
};

