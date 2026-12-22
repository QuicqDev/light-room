#pragma once
#include <shellapi.h>

namespace tray
{
constexpr UINT notify = WM_APP + 40, reopen = WM_APP + 41;
constexpr wchar_t marker[] = L"LightControlRoom.MainWindow";
NOTIFYICONDATAW icon{};
UINT taskbarCreated;
bool installed;
bool silent;
HANDLE launchGate;

void startSilent()
{
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!n || n >= MAX_PATH)
        return;
    wstring command = wstring(L"\"") + path + L"\" /tray";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(path, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
    {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

void quit(HWND w)
{
    if (silent)
        DestroyWindow(w);
    else
        EndDialog(w, 0);
}

BOOL CALLBACK findWindow(HWND w, LPARAM result)
{
    if (!GetPropW(w, marker))
        return TRUE;
    *reinterpret_cast<HWND *>(result) = w;
    return FALSE;
}

// Serialize only the interval before the dialog can receive activation messages.
int beginLaunch()
{
    launchGate = CreateMutexW(nullptr, FALSE, L"Local\\LightControlRoom.Launch");
    DWORD wait = WaitForSingleObject(launchGate, 10000);
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED)
        return 10;
    HWND existing{};
    EnumWindows(findWindow, reinterpret_cast<LPARAM>(&existing));
    if (!existing)
        return -1;
    if (silent)
        return 0;
    DWORD pid{};
    GetWindowThreadProcessId(existing, &pid);
    if (pid)
        AllowSetForegroundWindow(pid);
    return PostMessageW(existing, reopen, 0, 0) ? 0 : 10;
}

void releaseGate()
{
    if (launchGate)
    {
        ReleaseMutex(launchGate);
        CloseHandle(launchGate);
        launchGate = nullptr;
    }
}

void show(HWND w)
{
    if (!IsWindowVisible(w) && startupOn)
        SetDlgItemTextW(w, 50, (restoreSummary(false) + L"    |    " + restoreSummary(true)).c_str());
    ShowWindow(w, IsIconic(w) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(GetLastActivePopup(w));
}

void add(HWND w)
{
    installed = Shell_NotifyIconW(NIM_ADD, &icon) != FALSE;
    if (!installed && !silent && !IsWindowVisible(w))
        show(w);
}

void init(HWND w)
{
    auto load = [](int cx, int cy) {
        return (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON,
                                GetSystemMetrics(cx), GetSystemMetrics(cy), LR_SHARED);
    };
    auto smallIcon = load(SM_CXSMICON, SM_CYSMICON);
    SendMessageW(w, WM_SETICON, ICON_BIG, (LPARAM)load(SM_CXICON, SM_CYICON));
    SendMessageW(w, WM_SETICON, ICON_SMALL, (LPARAM)smallIcon);
    if (!launchGate)
        return; // Elevated dialogs and hidden tests never become resident.
    bool marked = SetPropW(w, marker, (HANDLE)1) != FALSE;
    releaseGate();
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    if (!marked || !smallIcon || !taskbarCreated)
    {
        if (silent)
            PostMessageW(w, WM_CLOSE, 0, 0);
        return;
    }
    icon.cbSize = sizeof icon;
    icon.hWnd = w;
    icon.uID = 1;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    icon.uCallbackMessage = notify;
    icon.hIcon = smallIcon;
    wcscpy_s(icon.szTip, L"Light Control Room");
    add(w);
}

bool handle(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_DESTROY)
    {
        RemovePropW(w, marker);
        if (installed)
            Shell_NotifyIconW(NIM_DELETE, &icon);
        installed = false;
        if (silent)
            PostQuitMessage(0);
        return false;
    }
    if (msg == reopen)
    {
        show(w);
        return true;
    }
    if (taskbarCreated && msg == taskbarCreated && icon.hWnd == w)
    {
        add(w);
        return true;
    }
    if (!installed)
        return false;
    if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL) ||
        (msg == WM_SYSCOMMAND && (wp & 0xfff0) == SC_MINIMIZE) ||
        (msg == WM_SIZE && wp == SIZE_MINIMIZED))
    {
        ShowWindow(w, SW_HIDE);
        return true;
    }
    if (msg != notify || wp != icon.uID)
        return false;
    if (lp == WM_LBUTTONUP || lp == NIN_KEYSELECT)
        show(w);
    else if (lp == WM_RBUTTONUP)
    {
        POINT pt{};
        GetCursorPos(&pt);
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, 1, L"&Open Light Control Room");
        AppendMenuW(menu, MF_STRING, 2, L"E&xit");
        SetMenuDefaultItem(menu, 1, FALSE);
        SetForegroundWindow(w);
        int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, w, nullptr);
        DestroyMenu(menu);
        PostMessageW(w, WM_NULL, 0, 0);
        if (choice == 1)
            show(w);
        else if (choice == 2)
            quit(w);
    }
    return true;
}
}
