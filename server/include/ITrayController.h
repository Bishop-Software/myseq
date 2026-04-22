#pragma once

/// Pure-virtual interface for system tray and window management
/// Allows dialog code to be decoupled from Win32 tray operations
class ITrayController
{
public:
    virtual ~ITrayController() = default;

    /// Minimize window to system tray
    virtual void Minimize() = 0;

    /// Restore window from system tray
    virtual void Restore() = 0;

    /// Show/hide window
    virtual void ShowWindow(bool show) = 0;

    /// Check if window is visible
    virtual bool IsWindowVisible() const = 0;

    /// Update tray tooltip
    virtual void UpdateTooltip(const char* text) = 0;

    /// Toggle "Start Minimized" menu state
    virtual void ToggleStartMinimized() = 0;
};

