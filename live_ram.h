#pragma once

// A session has at most one RAM writer. The normal desktop creates these
// events so it can also stop the elevated helper without another UAC prompt.
namespace liveRam
{
struct Handle
{
    HANDLE h;
    explicit Handle(HANDLE value) : h(value) {}
    Handle(const Handle &) = delete;
    ~Handle() { if (h) CloseHandle(h); }
};
constexpr wchar_t stopping[] = L"Local\\LightControlRoom.StopRam";
constexpr wchar_t finished[] = L"Local\\LightControlRoom.RamDone";
wstring readyName(DWORD pid) { return L"Local\\LightControlRoom.RamReady." + to_wstring(pid); }

bool active()
{
    Handle done(OpenEventW(SYNCHRONIZE, FALSE, finished));
    return done.h && WaitForSingleObject(done.h, 0) == WAIT_TIMEOUT;
}
bool stop()
{
    Handle done(OpenEventW(SYNCHRONIZE, FALSE, finished));
    if (!done.h)
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    if (WaitForSingleObject(done.h, 0) == WAIT_OBJECT_0)
        return true;
    Handle signal(OpenEventW(EVENT_MODIFY_STATE, FALSE, stopping));
    return signal.h && SetEvent(signal.h) && WaitForSingleObject(done.h, 6000) == WAIT_OBJECT_0;
}
void CALLBACK ownerGone(PVOID signal, BOOLEAN) { SetEvent((HANDLE)signal); }

int helper(const wstring &parameters)
{
    DWORD parent = 0, request = 0;
    Lighting l;
    wistringstream in(parameters);
    if (!admin() || !(in >> parent >> request >> l.mode >> l.speed >> l.primary >> l.secondary) ||
        !in.eof() || !l.valid(2) || !streamed(l.mode))
        return 4;
    Handle owner(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, parent));
    Handle ready(OpenEventW(EVENT_MODIFY_STATE, FALSE, readyName(request).c_str()));
    Handle cancel(OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, stopping));
    Handle done(OpenEventW(EVENT_MODIFY_STATE, FALSE, finished));
    wchar_t path[MAX_PATH]{};
    DWORD length = MAX_PATH;
    if (!owner.h || !ready.h || !cancel.h || !done.h ||
        !QueryFullProcessImageNameW(owner.h, 0, path, &length) || _wcsicmp(path, currentApp().c_str()))
        return 4;
    Handle single(CreateMutexW(nullptr, TRUE, L"Local\\LightControlRoom.RamWriter"));
    if (!single.h || GetLastError() == ERROR_ALREADY_EXISTS)
        return 4;
    HANDLE wait = nullptr;
    if (!RegisterWaitForSingleObject(&wait, owner.h, ownerGone, cancel.h, INFINITE, WT_EXECUTEONLYONCE))
        return 4;
    int result = 4;
    try
    {
        verify();
        conflicts();
        if (WaitForSingleObject(cancel.h, 0) == WAIT_TIMEOUT)
            result = streamRam(l, cancel.h, ready.h);
    }
    catch (...) {}
    UnregisterWaitEx(wait, INVALID_HANDLE_VALUE);
    CloseHandle(single.h);
    single.h = nullptr;
    SetEvent(done.h);
    return result;
}

bool start(HWND ui, const Lighting &l)
{
    if (!l.valid(2) || !streamed(l.mode))
        return false;
    DWORD parent = 0;
    if (!ui)
    {
        // The short-lived recovery command hands ownership to the resident tray.
        for (int attempt = 0; attempt < 40 && !ui; ++attempt)
        {
            EnumWindows(tray::findWindow, reinterpret_cast<LPARAM>(&ui));
            if (!ui)
                Sleep(50);
        }
    }
    if (!ui || !GetWindowThreadProcessId(ui, &parent))
        return false;
    Handle gate(CreateMutexW(nullptr, TRUE, L"Local\\LightControlRoom.SwitchRam"));
    if (!gate.h || GetLastError() == ERROR_ALREADY_EXISTS || !stop())
        return false;
    DWORD request = GetCurrentProcessId();
    Handle signal(CreateEventW(nullptr, TRUE, FALSE, stopping));
    Handle done(CreateEventW(nullptr, TRUE, FALSE, finished));
    Handle ready(CreateEventW(nullptr, TRUE, FALSE, readyName(request).c_str()));
    if (!signal.h || !done.h || !ready.h || !ResetEvent(signal.h) || !ResetEvent(done.h) || !ResetEvent(ready.h))
        return false;
    auto app = currentApp().wstring();
    wstring args = L"/animate " + to_wstring(parent) + L" " + to_wstring(request) + L" " +
                   to_wstring(l.mode) + L" " + to_wstring(l.speed) + L" " +
                   to_wstring(l.primary) + L" " + to_wstring(l.secondary);
    SHELLEXECUTEINFOW sh{};
    sh.cbSize = sizeof sh;
    sh.hwnd = ui;
    sh.lpVerb = L"runas";
    sh.lpFile = app.c_str();
    sh.lpParameters = args.c_str();
    sh.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    sh.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sh) || !sh.hProcess)
        return false;
    Handle process(sh.hProcess);
    HANDLE handles[] = {process.h, ready.h};
    if (WaitForMultipleObjects(2, handles, FALSE, 20000) == WAIT_OBJECT_0 + 1)
        return true;
    SetEvent(signal.h);
    return false;
}
} // namespace liveRam
