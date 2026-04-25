/*==============================================================================

	Copyright (C) 2006-2013  All developers at http://sourceforge.net/projects/seq

	This program is free software; you can redistribute it and/or
	modify it under the terms of the GNU General Public License
	as published by the Free Software Foundation; either version 2
	of the License, or (at your option) any later version.

	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with this program; if not, write to the Free Software
	Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

  ==============================================================================*/

#include "stdafx.h"

#include "MySEQ.server.h"

#include <WinSvc.h>
#include "time.h"
#include <ShellAPI.h>
#include <process.h>
#include <iostream>
#include <CommDlg.h>
#include <io.h>
#include <ShlObj.h>
#include <windowsx.h>   // GET_X_LPARAM, GET_Y_LPARAM for WM_CONTEXTMENU

#include "EQGameScanner.h"
#include "Win32ServerUiNotifier.h"
#include "LoggingServerUiNotifier.h"
#include <memory>

using std::string;
using std::cout;
using std::endl;
using std::ios;

// Credits:
//
// Code for minimizing to system tray gracefully borrowed from
// bobobobo's weblog http://bobobobo.wordpress.com
// which takes code from http://www.gidforums.com/t-5815.html
//
// Changing dialog extended style, so button for dialog shows in taskbar:
// Code taken from #Winprog FAQ http://winprog.org/faq

#define MAX_LOADSTRING 100

#define ID_TRAY_EXIT_CONTEXT_MENU_ITEM 3000
#define ID_TRAY_OPEN_CONTEXT_MENU_ITEM 3001
#define ID_TRAY_START_MINIMIZED_MENU_ITEM 3002
#define ID_TRAY_SEPARATOR_MENU_ITEM 3003
#define ID_TRAY_APP_ICON 6000
#define WM_TRAYICON (WM_USER + 1)

UINT WM_TASKBARCREATED = 0;
static std::unique_ptr<IServerUiNotifier> s_uiNotifier;

//#define _DEBUG_SERVICE

// Services Variables
LPCTSTR lpszServiceName = "MySEQServer";
LPCTSTR lpszServiceNameDisplay = "MySEQ Open";
SERVICE_STATUS m_ServiceStatus;
SERVICE_STATUS_HANDLE m_ServiceStatusHandle;

// background color - COLOR_3DFACE is the correct modern dialog background (replaces COLOR_MENU)
HBRUSH g_hbrBackground = GetSysColorBrush(COLOR_3DFACE);

// Status indicator colors with WCAG AA-compliant contrast on light backgrounds:
//   Starting  → dark amber  (replaces saturated red   #FF0000 — poor on white)
//   Listening → dark blue   (replaces pure blue       #0000FF — poor contrast)
//   Connected → dark green  (replaces pure green      #00FF00 — near-invisible on white)
static const COLORREF STATUS_COLOR_STARTING  = RGB(180,  90,   0);  // #B45A00 dark amber
static const COLORREF STATUS_COLOR_LISTENING = RGB(  0,  80, 160);  // #0050A0 dark blue
static const COLORREF STATUS_COLOR_CONNECTED = RGB(  0, 128,  64);  // #008040 dark green

// Global Variables:
HINSTANCE hInst; // current instance
MySEQServerAppContext g_appContext;

HWND h_Main = nullptr;
HWND h_MySEQServer = nullptr;
HWND h_EQGameScanner = nullptr;
HWND h_MyConsole = nullptr;
HWND h_NotePad = nullptr;
HMENU g_menu;

TCHAR eqFileName[_MAX_PATH];
TCHAR eqFilePath[_MAX_PATH];
TCHAR eqExeName[_MAX_PATH];

STARTUPINFO siStartupInfo;
PROCESS_INFORMATION piProcessInfo;

NOTIFYICONDATA g_notifyIconData;

BOOL kill_console = FALSE;

TCHAR szTitle[MAX_LOADSTRING];
TCHAR szWindowClass[MAX_LOADSTRING]; // the main window class name

int nClients = 0;

// Forward declarations of functions included in this code module:
ATOM MyRegisterClass(HINSTANCE hInstance);
BOOL InitInstance(HINSTANCE, int);
LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK ServerDialog(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK OffsetDialog(HWND, UINT, WPARAM, LPARAM);
BOOL WINAPI CtrlHandler(DWORD dwCtrlType);

// ---------------------------------------------------------------------------
// UI-layer helpers — called by Win32 message handlers.
// These functions call the ServerLogic layer and handle any UI-specific reporting.
// The actual business logic is now in the ServerLogic class.
// ---------------------------------------------------------------------------

// Load INI and config with error reporting to UI (if running in GUI mode)
static bool LoadIniAndConfig(bool reportToGui)
{
    MySEQServerAppContext &app = g_appContext;

    auto result = app.serverLogic.loadIniAndConfig();
    if (!result.success && reportToGui)
    {
        MessageBox(h_MySEQServer ? h_MySEQServer : nullptr, result.errorMessage.c_str(),
                   "Error Loading INI file", MB_OK | MB_ICONERROR);
    }
    return result.success;
}

// Reload offsets and return patch date string for UI display
static string ServerReloadOffsets()
{
    MySEQServerAppContext &app = g_appContext;
    return app.serverLogic.reloadOffsets();
}

void DoDebugLoop(void *dummy);

// Services Functions
void WINAPI ServiceMain(DWORD argc, LPTSTR *argv);

void WINAPI ServiceCtrlHandler(DWORD Opcode);

BOOL InstallService();

BOOL DeleteService();

void WINAPI ServiceMain(DWORD argc, LPTSTR *argv)
{
    MySEQServerAppContext &app = g_appContext;

    m_ServiceStatus.dwServiceType = SERVICE_WIN32;

    m_ServiceStatus.dwCurrentState = SERVICE_START_PENDING;

    m_ServiceStatus.dwControlsAccepted = SERVICE_ACCEPT_STOP;

    m_ServiceStatus.dwWin32ExitCode = 0;

    m_ServiceStatus.dwServiceSpecificExitCode = 0;

    m_ServiceStatus.dwCheckPoint = 0;

    m_ServiceStatus.dwWaitHint = 0;

    m_ServiceStatusHandle = RegisterServiceCtrlHandler(lpszServiceName, ServiceCtrlHandler);

    if (m_ServiceStatusHandle == (SERVICE_STATUS_HANDLE)0)
    {
        return;
    }

    m_ServiceStatus.dwCurrentState = SERVICE_RUNNING;

    m_ServiceStatus.dwCheckPoint = 0;

    m_ServiceStatus.dwWaitHint = 0;

    if (!SetServiceStatus(m_ServiceStatusHandle, &m_ServiceStatus))
    {
    }

    app.runtime.service_running = true;

    while (app.runtime.service_running)
    {
        // Start up service

        app.memReader.enableDebugPrivileges();

        if (!LoadIniAndConfig(false))
        {
            app.runtime.service_running = false;
            break;
        }

        app.netServer.init(&app.iniReader);

        app.netServer.closeListenerSocket();

        // A service will sit here on this step waiting for a client to connect.
        app.runtime.service_running = app.netServer.openListenerSocket(true);

        app.netServer.openClientSocket();

        // since we are non-blocking, for services, we will reload the ini
        // any new connection.  That way restarting services is not necessary
        // if the offsets are updated.

        if (!LoadIniAndConfig(false))
        {
            app.runtime.service_running = false;
            break;
        }

        app.netServer.init(&app.iniReader);

        if (app.memReader.openFirstProcess("eqgame"))
        {
            app.netServer.enterReceiveLoop(&app.memReader);
        }

        app.netServer.closeClientSocket();

        app.netServer.closeListenerSocket();

        WSACleanup();

        Sleep(3000);
    }

    return;
}

void WINAPI ServiceCtrlHandler(DWORD Opcode)
{
    MySEQServerAppContext &app = g_appContext;

    switch (Opcode)

    {

    case SERVICE_CONTROL_PAUSE:

        m_ServiceStatus.dwCurrentState = SERVICE_PAUSED;

        break;

    case SERVICE_CONTROL_CONTINUE:

        m_ServiceStatus.dwCurrentState = SERVICE_RUNNING;

        break;

    case SERVICE_CONTROL_STOP:

        m_ServiceStatus.dwWin32ExitCode = 0;

        m_ServiceStatus.dwCurrentState = SERVICE_STOPPED;

        m_ServiceStatus.dwCheckPoint = 0;

        m_ServiceStatus.dwWaitHint = 0;

        SetServiceStatus(m_ServiceStatusHandle, &m_ServiceStatus);

        app.runtime.service_running = false;

        break;

    case SERVICE_CONTROL_INTERROGATE:

        break;
    }

    return;
}

BOOL InstallService()
{
    SERVICE_DESCRIPTION sd;
    LPTSTR szDesc = TEXT("This is the MySEQ Open Service for Everquest");
    SC_HANDLE schSCManager;
    SC_HANDLE schService;
    TCHAR ServiceAppPath[MAX_PATH + 1];

    GetModuleFileNameA(0, ServiceAppPath, MAX_PATH);

    strcat_s(ServiceAppPath, " -k");

    schSCManager = OpenSCManager(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);

    if (schSCManager == nullptr)
    {

        return false;
    }
    LPCTSTR lpszBinaryPathName = ServiceAppPath;

    schService = CreateService(schSCManager, lpszServiceName,

                               lpszServiceNameDisplay, // service name to display

                               SERVICE_ALL_ACCESS, // desired access

                               SERVICE_WIN32_OWN_PROCESS, // service type

                               SERVICE_AUTO_START, // start type

                               SERVICE_ERROR_NORMAL, // error control type

                               lpszBinaryPathName, // service's binary

                               nullptr, // no load ordering group

                               nullptr, // no tag identifier

                               nullptr, // no dependencies

                               nullptr, // LocalSystem account

                               nullptr); // no password

    if (schService != nullptr)
    {
        sd.lpDescription = szDesc;
        ChangeServiceConfig2(schService, SERVICE_CONFIG_DESCRIPTION, &sd);
    }

    if (schService == nullptr)
    {
        return false;
    }

    CloseServiceHandle(schService);

    return true;
}

BOOL DeleteService()
{
    SC_HANDLE schSCManager;
    SC_HANDLE hService;

    schSCManager = OpenSCManager(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);

    if (schSCManager == nullptr)
        return false;

    hService = OpenService(schSCManager, lpszServiceName, SERVICE_ALL_ACCESS);

    if (hService == nullptr)
        return false;

    if (DeleteService(hService) == 0)
        return false;

    if (CloseServiceHandle(hService) == 0)
        return false;

    return true;
}

// Entry Point for WinMain

int APIENTRY _tWinMain(_In_ HINSTANCE hInstance,
                       _In_opt_ HINSTANCE hPrevInstance,
                       _In_ LPTSTR lpCmdLine,
                       _In_ int nCmdShow)
{
    MySEQServerAppContext &app = g_appContext;

    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);

    // Enable Per-Monitor DPI awareness programmatically as a defense-in-depth measure.
    // The manifest already requests PerMonitorV2; this API call ensures it on Windows 10 1607+
    // even if the manifest entry is stripped. Requires user32.dll which is always present.
    // We use GetProcAddress to avoid a hard link failure on Windows 7/8.
    if (HMODULE hUser32 = GetModuleHandleA("user32.dll"))
    {
        typedef BOOL (WINAPI *PFN_SetProcessDpiAwarenessContext)(HANDLE);
        auto pfn = reinterpret_cast<PFN_SetProcessDpiAwarenessContext>(
            GetProcAddress(hUser32, "SetProcessDpiAwarenessContext"));
        if (pfn)
        {
            // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = (HANDLE)-4
            pfn(reinterpret_cast<HANDLE>(-4));
        }
    }

    MSG msg = {0};
    HACCEL hAccelTable;

    // This is trigger for re-creating system tray icon if taskbar is restarted while minimized
    WM_TASKBARCREATED = RegisterWindowMessageA("TaskbarCreated");
    app.runtime.server_status = 0;
    app.runtime.check_delay = 0;
    // Read command line parameters

    int argc = 0;
    char **argv = nullptr;

    argc = __argc;
    argv = __argv;

    ReadArgs(argc, argv);

    string arg;

    if (argc > 1)
    {
        arg = argv[1];
        if (arg == "-i")
        {
            DeleteService();

            if (InstallService())
                MessageBox(nullptr, "MySEQ Open Services Installed Sucessfully", "MySEQ Open Service Installer", 0);
            else
                MessageBox(nullptr, "Error Installing MySEQ Open Services", "MySEQ Open Service Installer", 0);

            return 0;
        }

        if (arg == "-d")
        {
            if (DeleteService())
                MessageBox(nullptr, "MySEQ Open Services UnInstalled Sucessfully", "MySEQ Open Service Uninstaller", 0);
            else
                MessageBox(nullptr, "Error UnInstalling MySEQ Open Services", "MySEQ Open Service Uninstaller", 0);

            return 0;
        }

        if (arg == "-k")
        {
            SERVICE_TABLE_ENTRY DispatchTable[] = {{"MySEQServer", ServiceMain}, {nullptr, nullptr}};

            StartServiceCtrlDispatcher(DispatchTable);

            return 0;
        }
    }

    // Initialize global strings
    LoadString(hInstance, IDS_APP_TITLE, szTitle, MAX_LOADSTRING);
    LoadString(hInstance, IDC_MYSEQSERVER, szWindowClass, MAX_LOADSTRING);
    MyRegisterClass(hInstance);

    // Perform application initialization:
    if (!InitInstance(hInstance, nCmdShow))
    {
        return FALSE;
    }

    if (argc > 1 && (!app.runtime.console_mode && !app.runtime.debug_mode && !app.runtime.services && !app.runtime.otherini))
    {
        string arg;

        arg = argv[1];

        cout << "   Usage: server debug" << endl;
        cout << "          server console" << endl;
        cout << "          server -f [IniFileName]" << endl;
        cout << "          server -i" << endl;
        cout << "          server -d" << endl
             << endl;
        cout << "      debug - enter debug command line interface" << endl
             << endl;
        cout << "      console - run server as a console" << endl
             << endl;
        cout << "      -f   - Load alternate Ini FileName" << endl
             << endl;
        cout << "      -i   - Install server.exe as a service" << endl
             << endl;
        cout << "      -d   - Removed MySEQ server.exe which was installed as service." << endl
             << endl;

        return 0;
    }

    if (app.runtime.debug_mode)
    {
        cout << "========================" << endl
             << " MySEQ Server Debug Mode" << endl
             << "========================" << endl
             << endl;
    }
    else if (!app.runtime.services)
    {
        cout << "========================" << endl
             << "  MySEQServer v3.0.0.0  " << endl
             << "========================" << endl
             << endl
             << "This software is covered under the GNU Public License (GPL)" << endl
             << "Copyright MySEQ Project 2003-2013" << endl
             << endl;
    }

    // Debug priviledges allow us to peek inside the EQ process.
    app.memReader.enableDebugPrivileges();

    // Initialize ServerLogic with INI paths
    app.serverLogic.setIniPaths(app.iniFile, app.configIniFile);

    if (!LoadIniAndConfig(true))
        return 0;

    app.netServer.hwnd = h_Main;

    if (h_MySEQServer)
        s_uiNotifier.reset(new Win32ServerUiNotifier(h_MySEQServer));
    else
        s_uiNotifier.reset(new LoggingServerUiNotifier(true));
    app.netServer.setNotifier(s_uiNotifier.get());

    if (!app.runtime.debug_mode)
    {
        app.netServer.init(&app.iniReader);

        app.runtime.running = app.netServer.openListenerSocket(false);
        LPCSTR patchdate;
        patchdate = app.iniReader.patchDate.c_str();
        app.runtime.server_status = 1;
        if (h_MySEQServer)
        {
            SetDlgItemText(h_MySEQServer, IDC_TEXT_PATCH, patchdate);
            SetDlgItemText(h_MySEQServer, IDC_TEXT_STATUS, "Listening");
            SetDlgItemText(h_MySEQServer, IDC_TEXT_ZONE, "");
            SetDlgItemText(h_MySEQServer, IDC_TEXT_NAME, "");
        }
        if (s_uiNotifier)
            s_uiNotifier->OnLogEvent("Server started");

        if (app.iniReader.GetStartMinimized())
        {
            Minimize();
        }
        else
        {
            Restore();
        }
    }

    hAccelTable = LoadAccelerators(hInst, MAKEINTRESOURCE(IDC_MYSEQSERVER));

    // debug runs the debug console in a new thread
    if (app.runtime.debug_mode)
    {
        app.memReader.openFirstProcess("eqgame");
        _beginthread(DoDebugLoop, 0, nullptr);
    }
    int loop_counts = 0;

    // Main message loop:
    while (app.runtime.running)
    {
        GetMessage(&msg, nullptr, 0, 0);
        if (h_MySEQServer)
        {
            if (!TranslateAccelerator(msg.hwnd, hAccelTable, &msg) && !IsDialogMessage(h_MySEQServer, &msg))
            {
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
        }
    }

    // debug never opens a listener socket
    if (!app.runtime.debug_mode)
    {
        app.netServer.closeClientSocket();

        app.netServer.closeListenerSocket();

        WSACleanup();
    }

    if (h_MySEQServer)
    {
        if (!IsWindowVisible(h_MySEQServer))
        {
            Shell_NotifyIcon(NIM_DELETE, &g_notifyIconData);
        }
    }

    return 0;
}

//
//  FUNCTION: MyRegisterClass()
//
//  PURPOSE: Registers the window class.
//
//  COMMENTS:
//
//    This function and its usage are only necessary if you want this code
//    to be compatible with Win32 systems prior to the 'RegisterClassEx'
//    function that was added to Windows 95. It is important to call this function
//    so that the application will get 'well formed' small icons associated
//    with it.
//
ATOM MyRegisterClass(HINSTANCE hInstance)
{
    WNDCLASSEX wcex;

    wcex.cbSize = sizeof(WNDCLASSEX);

    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = WndProc;
    wcex.cbClsExtra = 0;
    wcex.cbWndExtra = 0;
    wcex.hInstance = hInstance;
    wcex.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_MYSEQSERVER));
    wcex.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW);
    wcex.lpszMenuName = nullptr;
    wcex.lpszClassName = szWindowClass;
    wcex.hIconSm = LoadIcon(wcex.hInstance, MAKEINTRESOURCE(IDI_MYSEQSERVER));
    return RegisterClassEx(&wcex);
}

//
//   FUNCTION: InitInstance(HINSTANCE, int)
//
//   PURPOSE: Saves instance handle and creates main window
//
//   COMMENTS:
//
//        In this function, we save the instance handle in a global variable and
//        create and display the main program window.
//
BOOL InitInstance(HINSTANCE hInstance, int nCmdShow)
{
    MySEQServerAppContext &app = g_appContext;

    HWND hWnd;
    hInst = hInstance; // Store instance handle in our global variable

#define WS_SERVERWINDOW (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_BORDER | \
                         WS_MINIMIZEBOX)

    // This is the main window for the application.  We might add stuff to it later.  But not now.
    hWnd = CreateWindow(szWindowClass, szTitle, WS_SERVERWINDOW,
                        CW_USEDEFAULT, CW_USEDEFAULT, 300, 250, nullptr, nullptr, hInstance, nullptr);

    if (!hWnd)
    {
        return FALSE;
    }

    h_Main = hWnd; // store global hwnd

    app.runtime.running = true;

    // We are running a modeless dialog attached to the parent main window which is hidden.
    // We use the main window for network communictions
    if (!app.runtime.console_mode && !app.runtime.debug_mode)
    {
        h_MySEQServer = CreateDialog(hInstance, MAKEINTRESOURCE(IDD_SERVERBOX), hWnd, ServerDialog);
    }

    // Set window style of dialog so it shows a button in task bar, with main window hidden.
    // When the dialog is minimized, i minimizes to the system tray.
    // Code taken from #Winprog FAQ (winprog.org/faq)
    DWORD dwStyle, dwNewStyle;
    SetLastError(0);
    dwStyle = GetWindowLong(h_MySEQServer, GWL_EXSTYLE);
    dwNewStyle = (dwStyle & (~WS_EX_TOOLWINDOW)) | WS_EX_APPWINDOW;
    SetWindowLong(h_MySEQServer, GWL_EXSTYLE, dwNewStyle);
    SetWindowPos(h_MySEQServer, nullptr, 0, 0, 0, 0, SWP_NOZORDER | SWP_NOMOVE | SWP_NOSIZE);

    // for debug mode, we open a console for use
    if (app.runtime.debug_mode || app.runtime.console_mode)
    {
        AllocConsole();
        // Redirect the streams to the console
        FILE *stream;
        freopen_s(&stream, "CON", "w", stdout);
        std::cout.clear();
        freopen_s(&stream, "CON", "r", stdin);
        std::cin.clear();
        ios::sync_with_stdio();
    }

    //ShowWindow(h_MySEQServer, SW_SHOW);
    ShowWindow(hWnd, SW_HIDE);

    UpdateWindow(hWnd);

    Sleep(100);

    h_MyConsole = GetConsoleWindow();

    // set up system tray
    memset(&g_notifyIconData, 0, sizeof(NOTIFYICONDATA));

    g_notifyIconData.cbSize = sizeof(NOTIFYICONDATA);

    /////
    // Tie the NOTIFYICONDATA struct to our
    // global HWND (that will have been initialized
    // before calling this function)
    g_notifyIconData.hWnd = h_MySEQServer;
    // Now GIVE the NOTIFYICON.. the thing that
    // will sit in the system tray, an ID.
    g_notifyIconData.uID = ID_TRAY_APP_ICON;
    // The COMBINATION of HWND and uID form
    // a UNIQUE identifier for EACH ITEM in the
    // system tray.  Windows knows which application
    // each icon in the system tray belongs to
    // by the HWND parameter.
    /////

    /////
    // Set up flags.
    g_notifyIconData.uFlags = NIF_ICON |    // promise that the hIcon member WILL BE A VALID ICON!!
                              NIF_MESSAGE | // when someone clicks on the system tray icon,
                              // we want a WM_ type message to be sent to our WNDPROC
                              NIF_TIP; // we're gonna provide a tooltip as well, son.

    g_notifyIconData.uCallbackMessage = WM_TRAYICON;

    g_notifyIconData.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_MYSEQSERVER));

    // set the tooltip text.  must be LESS THAN 64 chars
    strcpy_s(g_notifyIconData.szTip, TEXT(szTitle));
    //IDS_APP_TITLE
    // Set dialog window icon
    if (h_MySEQServer)
    {
        SendMessage(h_MySEQServer, WM_SETICON, ICON_SMALL, (LPARAM)LoadIcon(hInstance, MAKEINTRESOURCE(IDI_MYSEQSERVER)));
        SendMessage(h_MySEQServer, WM_SETICON, ICON_BIG, (LPARAM)LoadIcon(hInstance, MAKEINTRESOURCE(IDI_MYSEQSERVER)));

        // Set caption title to be executable name
        TCHAR AppPath[MAX_PATH + 1];
        GetModuleFileName(0, AppPath, MAX_PATH);
        string::size_type index = string(AppPath).find_last_of("\\/");
        string myfilename = string(AppPath).substr(index + 1, string(AppPath).size()).c_str();
        LPCSTR thisfilename = myfilename.c_str();
        SetWindowText(h_MySEQServer, thisfilename);
    }

    if (app.runtime.debug_mode || app.runtime.console_mode)
    {
        SendMessage(h_MyConsole, WM_SETICON, ICON_SMALL, (LPARAM)LoadIcon(hInstance, MAKEINTRESOURCE(IDI_MYSEQSERVER)));
        SendMessage(h_MyConsole, WM_SETICON, ICON_BIG, (LPARAM)LoadIcon(hInstance, MAKEINTRESOURCE(IDI_MYSEQSERVER)));

        // Set caption title to be executable name
        TCHAR AppPath[MAX_PATH + 1];
        GetModuleFileName(0, AppPath, MAX_PATH);
        string::size_type index = string(AppPath).find_last_of("\\/");
        string myfilename = string(AppPath).substr(index + 1, string(AppPath).size()).c_str();
        LPCSTR thisfilename = myfilename.c_str();
        SetWindowText(h_MyConsole, thisfilename);
    }

    // Set up process info for starting a notepad edit session
    memset(&siStartupInfo, 0, sizeof(siStartupInfo));
    memset(&piProcessInfo, 0, sizeof(piProcessInfo));

    siStartupInfo.cb = sizeof(siStartupInfo);

    return TRUE;
}

//
//  FUNCTION: WndProc(HWND, UINT, WPARAM, LPARAM)
//
//  PURPOSE:  Processes messages for the main window.
//
//  WM_COMMAND	- process the application menu
//  WM_PAINT	- Paint the main window
//  WM_DESTROY	- post a quit message and return
//
//
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    MySEQServerAppContext &app = g_appContext;

    int wmId, wmEvent;
    PAINTSTRUCT ps;
    HDC hdc;

    if (message == WM_TASKBARCREATED && h_MySEQServer != nullptr && !IsWindowVisible(h_MySEQServer))
    {
        Minimize();
        return 0;
    }

    switch (message)
    {
    //Winsock related message...
    case 1045:
        switch (lParam)
        {
        case FD_CONNECT: //Connected OK
            MessageBeep(MB_OK);
            fprintf(stdout, "New Connection Established.\n");
            app.netServer.closeClientSocket();
            break;

        case FD_CLOSE: //Lost connection
            MessageBeep(MB_ICONERROR);
            app.serverLogic.onClientDisconnected();
            if (s_uiNotifier)
                s_uiNotifier->OnLogEvent("Client disconnected");
            if (h_MySEQServer)
            {
                SetDlgItemText(h_MySEQServer, IDC_TEXT_STATUS, "Listening");
                SetDlgItemText(h_MySEQServer, IDC_TEXT_ZONE, "");
                SetDlgItemText(h_MySEQServer, IDC_TEXT_NAME, "");
            }
            fprintf(stdout, "Connection to MySEQ Client Lost.\n");
            break;

        case FD_READ: //Incoming data to receive
        {
            bool eqWasValid = app.memReader.isValid();
            bool disconnect = app.serverLogic.onDataReceived();
            // if eqgame was just lost, clear the zone/name display
            if (!eqWasValid && !app.memReader.isValid() && h_MySEQServer)
            {
                SetDlgItemText(h_MySEQServer, IDC_TEXT_ZONE, _T(""));
                SetDlgItemText(h_MySEQServer, IDC_TEXT_NAME, _T(""));
            }
            if (disconnect)
                app.netServer.closeClientSocket();
        }
        break;

        case FD_ACCEPT: //Incoming Client Connection
        {
            MessageBeep(MB_OK);
            app.serverLogic.onClientAccepted();
            if (s_uiNotifier)
            {
                if (app.runtime.server_status == 2)
                    s_uiNotifier->OnLogEvent("Client connected - EQ attached");
                else
                    s_uiNotifier->OnLogEvent("Client connected");
            }
            if (h_MySEQServer)
            {
                SetDlgItemText(h_MySEQServer, IDC_TEXT_STATUS,
                               app.runtime.server_status == 2 ? "Connected" : "Listening");
            }
        }
        break;

        case 658833440: // Connection crashed
        {
            app.serverLogic.onClientDisconnected();
            if (s_uiNotifier)
                s_uiNotifier->OnLogEvent("Client disconnected (connection reset)");
            if (h_MySEQServer)
            {
                SetDlgItemText(h_MySEQServer, IDC_TEXT_STATUS, "Listening");
                SetDlgItemText(h_MySEQServer, IDC_TEXT_ZONE, "");
                SetDlgItemText(h_MySEQServer, IDC_TEXT_NAME, "");
            }

            fprintf(stdout, "Connection to MySEQ Client Lost.\n");
        }
        break;
        }
        break;
    case WM_CREATE:
        // create the tray icon context menu
        g_menu = CreatePopupMenu();
        AppendMenu(g_menu, MF_STRING, ID_TRAY_START_MINIMIZED_MENU_ITEM, "Start Minimized");
        AppendMenu(g_menu, MF_SEPARATOR, ID_TRAY_SEPARATOR_MENU_ITEM, "");
        AppendMenu(g_menu, MF_STRING, ID_TRAY_OPEN_CONTEXT_MENU_ITEM, TEXT("Open Server"));
        AppendMenu(g_menu, MF_STRING, ID_TRAY_EXIT_CONTEXT_MENU_ITEM, TEXT("Exit MySEQ"));

        break;
    case WM_COMMAND:
        wmId = LOWORD(wParam);
        wmEvent = HIWORD(wParam);
        // Parse the menu selections:
        switch (wmId)
        {
        case IDM_ABOUT:
            //DialogBox(hInst, MAKEINTRESOURCE(IDD_SERVERBOX), hWnd, Server);
            break;
        case IDM_EXIT:
            DestroyWindow(hWnd);
            break;
        default:
            return DefWindowProc(hWnd, message, wParam, lParam);
        }
        break;
    case WM_PAINT:
        hdc = BeginPaint(hWnd, &ps);
        // TODO: Add any drawing code here...
        SetTextColor(hdc, GetSysColor(COLOR_MENUTEXT));
        TextOut(hdc, 10, 10, "Patch Date:", 11);
        //TextOut(hdc,10,30, "Offsets:", 8);
        //TextOut(hdc,10,50, "Port:", 5);
        //TextOut(hdc, 10,70, "Status:", 7);
        ///TextOut(hdc, 10,90, "Zone:", 5);
        //TextOut(hdc, 10,110,"Spawns:",7);
        //TextOut(hdc, 10,130,"Ground Items:",13);
        EndPaint(hWnd, &ps);
        break;

    case WM_CLOSE:
        DestroyWindow(hWnd);
        Shell_NotifyIcon(NIM_DELETE, &g_notifyIconData);
        //	Minimize() ;
        return 0;
        break;
    case WM_QUIT:
    case WM_DESTROY:
        app.runtime.running = false;
        FreeConsole();
        Shell_NotifyIcon(NIM_DELETE, &g_notifyIconData);
        PostQuitMessage(0);
        break;
    default:
        return DefWindowProc(hWnd, message, wParam, lParam);
    }
    return 0;
}

// Message handler for server dialog.
INT_PTR CALLBACK ServerDialog(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
    MySEQServerAppContext &app = g_appContext;

    UNREFERENCED_PARAMETER(lParam);

    switch (message)
    {
    case WM_INITDIALOG:
        return (INT_PTR)TRUE;
    case WM_CTLCOLORDLG:
        return (INT_PTR)g_hbrBackground;
    case WM_CTLCOLORSTATIC: {
        HDC hdcStatic = (HDC)wParam;
        switch (GetDlgCtrlID((HWND)lParam))
        {
        case IDC_TEXT_STATUS:
            if (app.runtime.server_status == 0) // Starting Up
                SetTextColor(hdcStatic, STATUS_COLOR_STARTING);
            else if (app.runtime.server_status == 1) // Listening / no eqgame
                SetTextColor(hdcStatic, STATUS_COLOR_LISTENING);
            else // Connected with EQGame
                SetTextColor(hdcStatic, STATUS_COLOR_CONNECTED);
            break;
        default:
            SetTextColor(hdcStatic, GetSysColor(COLOR_MENUTEXT));
        }
        SetBkMode(hdcStatic, TRANSPARENT);
        return (INT_PTR)g_hbrBackground;
    }
    break;

    case WM_CONTEXTMENU: {
        // Right-click copy-to-clipboard on copyable status labels
        HWND hCtrl = (HWND)wParam;
        int ctrlId = GetDlgCtrlID(hCtrl);

        // Only show copy menu for these informational fields
        static const int copyableIds[] = {
            IDC_TEXT_STATUS, IDC_TEXT_ZONE, IDC_TEXT_NAME,
            IDC_TEXT_PRIMARY, IDC_TEXT_PORT, IDC_TEXT_PATCH,
            IDC_TEXT_ZONEADDR, IDC_TEXT_TARGETADDR, IDC_TEXT_SPAWNHEADER,
            IDC_TEXT_CHARINFO, IDC_ITEMSADDR, IDC_TEXT_WORLDADDR
        };
        bool isCopyable = false;
        for (int id : copyableIds)
            if (ctrlId == id) { isCopyable = true; break; }

        if (isCopyable)
        {
            // Get the current text of the control
            char text[512] = {0};
            GetWindowTextA(hCtrl, text, sizeof(text));

            // Show context menu
            HMENU hMenu = CreatePopupMenu();
            AppendMenuA(hMenu, MF_STRING, 1, "Copy");
            if (text[0] == '\0')
                EnableMenuItem(hMenu, 1, MF_GRAYED);

            POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                     pt.x, pt.y, 0, hDlg, nullptr);
            DestroyMenu(hMenu);

            if (cmd == 1 && text[0] != '\0')
            {
                // Copy to clipboard
                size_t len = strlen(text) + 1;
                HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, len);
                if (hMem)
                {
                    memcpy(GlobalLock(hMem), text, len);
                    GlobalUnlock(hMem);
                    if (OpenClipboard(hDlg))
                    {
                        EmptyClipboard();
                        SetClipboardData(CF_TEXT, hMem);
                        CloseClipboard();
                    }
                    else
                    {
                        GlobalFree(hMem);
                    }
                }
            }
            return (INT_PTR)TRUE;
        }
        break;
    }

    case WM_COMMAND:
        if (LOWORD(wParam) == IDCLOSE || LOWORD(wParam) == IDCANCEL)
        {
            app.runtime.running = false;
            EndDialog(hDlg, LOWORD(wParam));
            FreeConsole();
            PostQuitMessage(0);
            return (INT_PTR)TRUE;
        }
        if (LOWORD(wParam) == IDC_BUTTON1)
        {
            // edit offsets
            DWORD dwStatus;
            GetExitCodeProcess(piProcessInfo.hProcess, &dwStatus);
            if (dwStatus != STILL_ACTIVE)
            {
                // Check in case notepad.exe not in C:\Windows
                TCHAR basePath[_MAX_PATH + 1];
                TCHAR notePad[MAX_PATH + 1];
                if (!GetWindowsDirectory(basePath, MAX_PATH))
                    cout << "Windows directory lookup failed";
                strcpy_s(notePad, basePath);
                strcat_s(notePad, "\\NOTEPAD.exe");
                if (_access(notePad, 0) != 0)
                {
                    strcpy_s(notePad, basePath);
                    strcat_s(notePad, "\\System32\\NOTEPAD.exe");
                    if (_access(notePad, 0) != 0)
                    {
                        strcpy_s(notePad, basePath);
                        strcat_s(notePad, "\\SysWOW64\\NOTEPAD.exe");
                    }
                }

                // we need to add a space in front of file opening, for command line
                TCHAR commandLine[MAX_PATH];
                strcpy_s(commandLine, " ");
                strcat_s(commandLine, app.iniFile);
                CreateProcess(notePad,
                              commandLine,
                              0,
                              0,
                              FALSE,
                              CREATE_DEFAULT_ERROR_MODE,
                              0, 0,
                              &siStartupInfo,
                              &piProcessInfo);
            }
        }
        if (LOWORD(wParam) == IDC_BUTTON2)
        {
            // reload offsets
            string patchdate = ServerReloadOffsets();
            if (!patchdate.empty())
                SetDlgItemText(h_MySEQServer, IDC_TEXT_PATCH, patchdate.c_str());
            if (s_uiNotifier)
                s_uiNotifier->OnLogEvent("Offsets reloaded");
        }
        if (LOWORD(wParam) == IDC_BUTTON3)
        {
            // list local IP Addresses
            app.netServer.listIPAddresses();
        }
        if (LOWORD(wParam) == IDC_BUTTON4)
        {
            // show dialog for smart offset finder
            DialogBox(GetModuleHandle(nullptr), MAKEINTRESOURCE(IDD_EQOFFSETSFINDER), h_MySEQServer, OffsetDialog);
        }
        break;

    case WM_SYSCOMMAND:
        switch (wParam)
        {
        case SC_MINIMIZE: {
            // do stuff
            Minimize();
            return (INT_PTR)TRUE;
            break;
        }
        default:
            break;
        }

    case WM_TRAYICON: {
        switch (wParam)
        {
        case ID_TRAY_APP_ICON:
            break;
        }

        // the mouse button has been released.
        /*if (lParam == WM_LBUTTONUP)
				
				{
					Restore();
				}
				else */
        if (lParam == WM_LBUTTONDBLCLK)
        {
            Restore();
        }
        else if (lParam == WM_RBUTTONDOWN) // I'm using WM_RBUTTONDOWN here because
        {
            // it gives the app a more responsive feel.  Some apps
            // DO use this trick as well.  Right clicks won't make
            // the icon disappear, so you don't get any annoying behavior
            // with this (try it out!)

            // Get current mouse position.
            POINT curPoint;
            GetCursorPos(&curPoint);

            // should SetForegroundWindow according
            // to original poster so the popup shows on top
            SetForegroundWindow(hDlg);

            // TrackPopupMenu blocks the app until TrackPopupMenu returns
            UINT clicked = TrackPopupMenu(g_menu,
                                          TPM_RETURNCMD | TPM_NONOTIFY, // don't send me WM_COMMAND messages about this window, instead return the identifier of the clicked menu item
                                          curPoint.x,
                                          curPoint.y,
                                          0,
                                          hDlg,
                                          nullptr);

            if (clicked == ID_TRAY_EXIT_CONTEXT_MENU_ITEM)
            {
                // quit the application.
                Shell_NotifyIcon(NIM_DELETE, &g_notifyIconData);
                app.runtime.running = false;
                EndDialog(hDlg, (INT_PTR)clicked);
                FreeConsole();
                PostQuitMessage(0);
            }
            else if (clicked == ID_TRAY_OPEN_CONTEXT_MENU_ITEM)
            {
                Restore();
            }
            else if (clicked == ID_TRAY_START_MINIMIZED_MENU_ITEM)
            {
                ToggleStartMinimized();

                if (app.iniReader.GetStartMinimized())
                    CheckMenuItem(g_menu, ID_TRAY_START_MINIMIZED_MENU_ITEM, MF_CHECKED);
                else
                    CheckMenuItem(g_menu, ID_TRAY_START_MINIMIZED_MENU_ITEM, MF_UNCHECKED);
            }
        }
    } // end of case WM_TRAYICON:
    break;
    }
    return (INT_PTR)FALSE;
}

// ---------------------------------------------------------------------------
// Async scan support for OffsetDialog
// ---------------------------------------------------------------------------

static constexpr UINT WM_SCAN_COMPLETE = WM_USER + 2;

namespace {
struct ScanAsyncResult {
    ScanResult primary;
    string     secondary;
    bool writeOut    = false;
    bool isSecondary = false;
};

struct ScanThreadParams {
    HWND                   hDlg;
    EQGameScanner         *scanner;
    IniReaderInterface    *iniReader;
    NetworkServerInterface *netServer;
    bool writeOut;
    bool isSecondary;
};
} // namespace

static void __cdecl ScanThreadProc(void *arg)
{
    auto *p = static_cast<ScanThreadParams *>(arg);
    auto *r = new ScanAsyncResult();
    r->writeOut    = p->writeOut;
    r->isSecondary = p->isSecondary;
    if (p->isSecondary)
        r->secondary = p->scanner->ScanSecondary(p->iniReader, p->netServer);
    else
        r->primary = p->scanner->ScanExecutable(p->iniReader, p->netServer, p->writeOut);
    PostMessage(p->hDlg, WM_SCAN_COMPLETE, 0, reinterpret_cast<LPARAM>(r));
    delete p;
    _endthread();
}

static void BeginScan(HWND hDlg, EQGameScanner *scanner, IniReaderInterface *ini,
                      NetworkServerInterface *net, bool writeOut, bool isSecondary)
{
    SetDlgItemText(hDlg, IDC_EDIT2, "Scanning...");
    EnableWindow(GetDlgItem(hDlg, IDOK),        FALSE);
    EnableWindow(GetDlgItem(hDlg, IDC_BUTTON1), FALSE);
    EnableWindow(GetDlgItem(hDlg, IDC_BUTTON2), FALSE);
    EnableWindow(GetDlgItem(hDlg, IDC_BUTTON3), FALSE);
    EnableWindow(GetDlgItem(hDlg, IDCANCEL),    FALSE);
    auto *p = new ScanThreadParams{hDlg, scanner, ini, net, writeOut, isSecondary};
    _beginthread(ScanThreadProc, 0, p);
}

INT_PTR CALLBACK OffsetDialog(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
    MySEQServerAppContext &app = g_appContext;

    switch (message)
    {
    case WM_INITDIALOG: {
        // attempt to set initial eqgame.exe values
        if (eqFileName[0] == _T('\0'))
        {
            TCHAR szChkFile[_MAX_PATH];
            TCHAR szPath[_MAX_PATH];

            // Helper lambda: set eqFileName if szChkFile exists on disk.
            auto tryPath = [&](const char *dir, const char *suffix) -> bool {
                strcpy_s(szPath, dir);
                strcat_s(szPath, suffix);
                strcpy_s(szChkFile, szPath);
                strcat_s(szChkFile, "\\eqgame.exe");
                if (_access(szChkFile, 0) == 0)
                {
                    strcpy_s(eqFileName, szChkFile);
                    return true;
                }
                return false;
            };

            // 1. Steam: read install path from registry (can be on any drive).
            HKEY hKey = nullptr;
            if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Valve\\Steam", 0, KEY_READ, &hKey) == ERROR_SUCCESS ||
                RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\WOW6432Node\\Valve\\Steam", 0, KEY_READ, &hKey) == ERROR_SUCCESS)
            {
                char steamPath[_MAX_PATH] = {};
                DWORD len = sizeof(steamPath);
                if (RegQueryValueExA(hKey, "SteamPath", nullptr, nullptr, (LPBYTE)steamPath, &len) == ERROR_SUCCESS ||
                    RegQueryValueExA(hKey, "InstallPath", nullptr, nullptr, (LPBYTE)steamPath, &len) == ERROR_SUCCESS)
                {
                    // Normalize forward slashes to backslashes.
                    for (char *p = steamPath; *p; ++p)
                        if (*p == '/') *p = '\\';
                    tryPath(steamPath, "\\steamapps\\common\\Everquest F2P") ||
                    tryPath(steamPath, "\\steamapps\\common\\EverQuest");
                }
                RegCloseKey(hKey);
            }

            // 2. Legacy SOE / Daybreak install paths under Program Files.
            if (eqFileName[0] == _T('\0'))
            {
                TCHAR basePath[_MAX_PATH];
                if (SUCCEEDED(SHGetFolderPath(nullptr, CSIDL_PROGRAM_FILES, nullptr, 0, basePath)))
                {
                    tryPath(basePath, "\\Sony Online Entertainment\\Installed Games\\EverQuest") ||
                    tryPath(basePath, "\\sony\\everquest") ||
                    tryPath(basePath, "\\soe\\everquest") ||
                    tryPath(basePath, "\\Daybreak Game Company\\Installed Games\\EverQuest") ||
                    tryPath(basePath, "\\everquest");
                }
            }
        }

        if (eqFileName[0] != _T('\0'))
            SetDlgItemText(hDlg, IDC_EQFILENAME, eqFileName);

        return TRUE;
    }
    break;
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK: {
            app.scanner.setExe(eqFileName);
            BeginScan(hDlg, &app.scanner, &app.iniReader, &app.netServer, false, false);
            break;
        }
        case IDC_BUTTON2: {
            app.scanner.setExe(eqFileName);
            BeginScan(hDlg, &app.scanner, &app.iniReader, &app.netServer, true, false);
            break;
        }
        case IDC_BUTTON3: {
            app.scanner.setExe(eqFileName);
            BeginScan(hDlg, &app.scanner, &app.iniReader, &app.netServer, false, true);
            break;
        }
        case IDCANCEL:
            EndDialog(hDlg, IDCANCEL);
            break;
        case IDC_BUTTON1:

            GetDlgItemText(hDlg, IDC_EQFILENAME, eqFileName, _MAX_PATH);
            OPENFILENAME ofn;
            ZeroMemory(&ofn, sizeof(ofn));
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hDlg;
            ofn.lpstrFilter = "EverQuest Executable (eqgame.exe)\0eqgame.exe\0All Files (*.*)\0*.*\0";

            ofn.nMaxFile = _MAX_PATH;
            // if we have an already selected eqgame, set path to it's patch

            // no eqgame selected, so use some defaults paths
            // check these first
            // "c:\program files\sony online entertainment\installed games\everquest\"
            // "c:\program files\sony\everquest\"
            // "c:\program files\soe\everquest\"
            // "c:\program files\everquest\"
            TCHAR basePath[_MAX_PATH];
            TCHAR szChkFile[_MAX_PATH];
            if (eqExeName[0] == _T('\0'))
            {
                if (SUCCEEDED(SHGetFolderPath(nullptr, CSIDL_PROGRAM_FILES, nullptr, 0, basePath)))
                {
                    strcpy_s(eqFilePath, basePath);
                    strcat_s(eqFilePath, R"(\Sony Online Entertainment\Installed Games\EverQuest)");
                    if (_access(eqFilePath, 0) == 0)
                    {
                        ofn.lpstrInitialDir = eqFilePath;
                        strcpy_s(szChkFile, eqFilePath);
                        strcat_s(szChkFile, "\\eqgame.exe");
                        if (_access(eqFilePath, 0) == 0)
                        {
                            strcpy_s(eqFileName, szChkFile);
                            strcpy_s(eqExeName, "eqgame.exe");
                        }
                    }
                    strcpy_s(eqFilePath, basePath);
                    strcat_s(eqFilePath, "\\sony\\everquest");
                    if (_access(eqFilePath, 0) == 0)
                    {
                        ofn.lpstrInitialDir = eqFilePath;
                        strcpy_s(szChkFile, eqFilePath);
                        strcat_s(szChkFile, "\\eqgame.exe");
                        if (_access(eqFilePath, 0) == 0)
                        {
                            strcpy_s(eqFileName, szChkFile);
                            strcpy_s(eqExeName, "eqgame.exe");
                        }
                    }
                    if (eqExeName[0] == _T('\0'))
                    {
                        // attempt 2
                        strcpy_s(eqFilePath, basePath);
                        strcat_s(eqFilePath, "\\soe\\everquest");
                        if (_access(eqFilePath, 0) == 0)
                        {
                            ofn.lpstrInitialDir = eqFilePath;
                            strcpy_s(szChkFile, eqFilePath);
                            strcat_s(szChkFile, "\\eqgame.exe");
                            if (_access(eqFilePath, 0) == 0)
                            {
                                strcpy_s(eqFileName, szChkFile);
                                strcpy_s(eqExeName, "eqgame.exe");
                            }
                        }
                    }
                    if (eqExeName[0] == _T('\0'))
                    {
                        // attempt 2
                        strcpy_s(eqFilePath, basePath);
                        strcat_s(eqFilePath, "\\everquest");
                        if (_access(eqFilePath, 0) == 0)
                        {
                            ofn.lpstrInitialDir = eqFilePath;
                            strcpy_s(szChkFile, eqFilePath);
                            strcat_s(szChkFile, "\\eqgame.exe");
                            if (_access(eqFilePath, 0) == 0)
                            {
                                strcpy_s(eqFileName, szChkFile);
                                strcpy_s(eqExeName, "eqgame.exe");
                            }
                        }
                    }
                    if (eqExeName[0] == _T('\0'))
                    {
                        GetCurrentDirectory(_MAX_PATH, eqFilePath);
                        ofn.lpstrInitialDir = eqFilePath;
                        strcpy_s(szChkFile, eqFilePath);
                        strcat_s(szChkFile, "\\eqgame.exe");
                        if (_access(eqFilePath, 0) == 0)
                        {
                            strcpy_s(eqFileName, szChkFile);
                            strcpy_s(eqExeName, "eqgame.exe");
                        }
                    }
                }
            }
            if (ofn.lpstrInitialDir == 0)
            {
                if (eqFilePath[0] == _T('\0'))
                    GetCurrentDirectory(_MAX_PATH, eqFilePath);
                ofn.lpstrInitialDir = eqFilePath;
            }
            ofn.lpstrFile = eqExeName;

            ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
            ofn.lpstrDefExt = "exe";
            struct _stat buffer;
            memset((void *)&buffer, 0, sizeof(buffer));
            int ret_val = 0;
            if (GetOpenFileName(&ofn))
            {

                strcpy_s(eqFileName, eqExeName);
                SetDlgItemText(hDlg, IDC_EDIT2, "");
                SetDlgItemText(hDlg, IDC_EQFILENAME, eqFileName);
            }

            break;
        }
        break;
    case WM_SCAN_COMPLETE: {
        auto *r = reinterpret_cast<ScanAsyncResult *>(lParam);
        EnableWindow(GetDlgItem(hDlg, IDOK),        TRUE);
        EnableWindow(GetDlgItem(hDlg, IDC_BUTTON1), TRUE);
        EnableWindow(GetDlgItem(hDlg, IDC_BUTTON3), TRUE);
        EnableWindow(GetDlgItem(hDlg, IDCANCEL),    TRUE);
        if (r->isSecondary) {
            SetDlgItemText(hDlg, IDC_EDIT2, r->secondary.c_str());
            if (s_uiNotifier)
                s_uiNotifier->OnLogEvent("Secondary scan complete");
        } else {
            SetDlgItemText(hDlg, IDC_EDIT2, r->primary.output.c_str());
            if (r->primary.hasAddressMismatch)
                EnableWindow(GetDlgItem(hDlg, IDC_BUTTON2), TRUE);
            if (r->writeOut && r->primary.reload) {
                string patchdate = ServerReloadOffsets();
                if (!patchdate.empty())
                    SetDlgItemText(h_MySEQServer, IDC_TEXT_PATCH, patchdate.c_str());
                if (s_uiNotifier)
                    s_uiNotifier->OnLogEvent("Scan complete — offsets written");
            } else {
                if (s_uiNotifier)
                    s_uiNotifier->OnLogEvent("Primary scan complete");
            }
        }
        delete r;
        return (INT_PTR)TRUE;
    }
    default:
        return FALSE;
    }
    return TRUE;
}

void ReadArgs(int argc, char *argv[])
{
    MySEQServerAppContext &app = g_appContext;

    string arg;

    if (argc > 1)

        arg = argv[1];

    app.runtime.debug_mode = (arg == "debug");

    app.runtime.console_mode = (arg == "console");

    app.runtime.services = (arg == "-k");

    app.runtime.otherini = (arg == "-f");

    if ((arg == "-f") && (argc > 2))
    {
        string::size_type index = string(argv[2]).find_last_of("\\/");
        if (index != -1)
        {
            // assume that it contains entire path and file name
            strcpy_s(app.iniFile, argv[2]);
        }
        else
        {
            GetCurrentDirectory(_MAX_PATH, app.iniFile);

            strcat_s(app.iniFile, "\\");

            strcat_s(app.iniFile, argv[2]);
        }
        GetCurrentDirectory(_MAX_PATH, app.configIniFile);
        strcat_s(app.configIniFile, "\\config.ini");
    }
    else if (arg == "-k")
    {
        TCHAR AppPath[MAX_PATH + 1];
        string mypath;
        app.iniFile[0] = _T('\0');
        GetModuleFileName(0, AppPath, MAX_PATH);
        string::size_type index = string(AppPath).find_last_of("\\/");
        mypath = string(AppPath).substr(0, index);
        string(mypath)._Copy_s(app.iniFile, MAX_PATH, index, 0);
        string(mypath)._Copy_s(app.configIniFile, _MAX_PATH, index, 0);

        strcat_s(app.iniFile, "\\myseqserver.ini");
        strcat_s(app.configIniFile, "\\config.ini");

#ifdef _DEBUG_CONSOLE

        AllocConsole();
        // Redirect the streams to the console
        FILE *stream;
        freopen_s(&stream, "CON", "w", stdout);
        std::cout.clear();
        freopen_s(&stream, "CON", "r", stdin);
        std::cin.clear();

        ios::sync_with_stdio();

        printf("%s\n", AppPath);
        printf("%s\n", mypath);
        printf("%s\n", app.iniFile);
#endif
    }
    else
    {
        TCHAR AppPath[MAX_PATH + 1];
        string mypath;
        app.iniFile[0] = _T('\0');
        GetModuleFileName(0, AppPath, MAX_PATH);
        string::size_type index = string(AppPath).find_last_of("\\/");
        mypath = string(AppPath).substr(0, index);
        string(mypath)._Copy_s(app.iniFile, MAX_PATH, index, 0);
        string(mypath)._Copy_s(app.configIniFile, _MAX_PATH, index, 0);

        strcat_s(app.iniFile, "\\myseqserver.ini");
        strcat_s(app.configIniFile, "\\config.ini");
    }
}

void DoDebugLoop(void *dummy)
{
    MySEQServerAppContext &app = g_appContext;

    app.debugger.enterDebugLoop(&app.memReader, &app.iniReader);

    app.runtime.running = false;

    ShowWindow(h_MyConsole, SW_HIDE);

    ExitProcess(3);
}

void Minimize()
{
    MySEQServerAppContext &app = g_appContext;

    // Update whether the Start Minimized is checked.
    if (app.iniReader.GetStartMinimized())
        CheckMenuItem(g_menu, ID_TRAY_START_MINIMIZED_MENU_ITEM, MF_CHECKED);
    else
        CheckMenuItem(g_menu, ID_TRAY_START_MINIMIZED_MENU_ITEM, MF_UNCHECKED);

    // add the icon to the system tray
    Shell_NotifyIcon(NIM_ADD, &g_notifyIconData);

    // hide the console
    ShowWindow(h_MySEQServer, SW_HIDE);
}

void Restore()
{
    // Remove the icon from the system tray
    Shell_NotifyIcon(NIM_DELETE, &g_notifyIconData);

    // ..and show the window
    ShowWindow(h_MySEQServer, SW_SHOW);
}

void ToggleStartMinimized()
{
    g_appContext.iniReader.ToggleStartMinimized();
}

