#pragma once

#include "IServerUiNotifier.h"
#include "resource.h"
#include <windows.h>
#include <string>

/// IServerUiNotifier implementation for interactive (GUI dialog) mode.
/// Translates notifier calls into SetDlgItemText / MessageBox operations.
class Win32ServerUiNotifier : public IServerUiNotifier
{
public:
    explicit Win32ServerUiNotifier(HWND hDlg) : m_hDlg(hDlg) {}
    ~Win32ServerUiNotifier() override = default;

    void OnStatusUpdate(const ServerStatusSnapshot& s) override
    {
        if (!m_hDlg)
            return;

        if (!s.patchDate.empty())
            SetDlgItemText(m_hDlg, IDC_TEXT_PATCH, s.patchDate.c_str());
        if (!s.statusText.empty())
            SetDlgItemText(m_hDlg, IDC_TEXT_STATUS, s.statusText.c_str());
        if (!s.primaryAddress.empty())
            SetDlgItemText(m_hDlg, IDC_TEXT_PRIMARY, s.primaryAddress.c_str());
        if (s.port > 0)
        {
            char buf[32];
            _itoa_s(s.port, buf, 10);
            SetDlgItemText(m_hDlg, IDC_TEXT_PORT, buf);
        }

        if (s.clearZoneAndName)
        {
            SetDlgItemText(m_hDlg, IDC_TEXT_ZONE, "");
            SetDlgItemText(m_hDlg, IDC_TEXT_NAME, "");
        }
        else
        {
            if (!s.zone.empty())
                SetDlgItemText(m_hDlg, IDC_TEXT_ZONE, s.zone.c_str());
            if (!s.characterName.empty())
                SetDlgItemText(m_hDlg, IDC_TEXT_NAME, s.characterName.c_str());
        }

        if (s.npcCount >= 0)
        {
            char buf[32];
            _itoa_s(s.npcCount, buf, 10);
            SetDlgItemText(m_hDlg, IDC_TEXT_SPAWNS, buf);
        }
        if (s.pcCount >= 0)
        {
            char buf[32];
            _itoa_s(s.pcCount, buf, 10);
            SetDlgItemText(m_hDlg, IDC_TEXT_SPAWNS2, buf);
        }
        if (s.corpseCount >= 0)
        {
            char buf[32];
            _itoa_s(s.corpseCount, buf, 10);
            SetDlgItemText(m_hDlg, IDC_TEXT_SPAWNS3, buf);
        }
        if (s.itemCount >= 0)
        {
            char buf[32];
            _itoa_s(s.itemCount, buf, 10);
            SetDlgItemText(m_hDlg, IDC_TEXT_ITEMS, buf);
        }

        if (!s.spawnListAddr.empty())
            SetDlgItemText(m_hDlg, IDC_TEXT_SPAWNHEADER, s.spawnListAddr.c_str());
        if (!s.selfAddr.empty())
            SetDlgItemText(m_hDlg, IDC_TEXT_CHARINFO, s.selfAddr.c_str());
        if (!s.targetAddr.empty())
            SetDlgItemText(m_hDlg, IDC_TEXT_TARGETADDR, s.targetAddr.c_str());
        if (!s.zoneNameAddr.empty())
            SetDlgItemText(m_hDlg, IDC_TEXT_ZONEADDR, s.zoneNameAddr.c_str());
        if (!s.groundAddr.empty())
            SetDlgItemText(m_hDlg, IDC_ITEMSADDR, s.groundAddr.c_str());
        if (!s.worldAddr.empty())
            SetDlgItemText(m_hDlg, IDC_TEXT_WORLDADDR, s.worldAddr.c_str());
    }

    void OnInfo(const std::string& title, const std::string& message) override
    {
        MessageBox(m_hDlg, message.c_str(), title.c_str(), MB_OK | MB_TOPMOST | MB_ICONINFORMATION);
    }

    void OnError(const std::string& title, const std::string& message) override
    {
        MessageBox(m_hDlg, message.c_str(), title.c_str(), MB_OK | MB_TOPMOST | MB_ICONERROR);
    }

    void OnConnectionStateChanged(const ServerConnectionEvent& evt) override
    {
        if (!m_hDlg)
            return;
        if (evt.error)
            SetDlgItemText(m_hDlg, IDC_TEXT_STATUS, "Error");
        else if (evt.connected)
            SetDlgItemText(m_hDlg, IDC_TEXT_STATUS, "Connected");
        else if (evt.listening)
            SetDlgItemText(m_hDlg, IDC_TEXT_STATUS, "Listening");
        else if (evt.paused)
            SetDlgItemText(m_hDlg, IDC_TEXT_STATUS, "Paused");
    }

private:
    HWND m_hDlg;
};
