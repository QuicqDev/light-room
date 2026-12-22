#pragma once
// Register a per-user wake event without an installed service or elevated task.
void setWakeTask(bool enable)
{
    auto r = FindResourceW(nullptr, MAKEINTRESOURCE(2), RT_RCDATA);
    if (!r)
        throw runtime_error("Wake task definition missing.");
    string raw((char *)LockResource(LoadResource(nullptr, r)), SizeofResource(nullptr, r));
    wstring script = wstring(L"$enable=") + (enable ? L"$true" : L"$false") + L";$parentId=" +
                     to_wstring(GetCurrentProcessId()) + L";" + wstring(raw.begin(), raw.end());
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    wstring ps = wstring(sys) + LR"(\WindowsPowerShell\v1.0\powershell.exe)";
    wstring cmd = L"\"" + ps + L"\" -NoLogo -NoProfile -NonInteractive -Command \"";
    for (auto c : script)
    {
        if (c == '"')
            cmd += L'\\';
        cmd += c;
    }
    cmd += L'"';
    PROCESS_INFORMATION pi{};
    STARTUPINFOW si{};
    si.cb = sizeof si;
    if (!CreateProcessW(ps.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, sys, &si, &pi))
        throw runtime_error("Task Scheduler setup failed.");
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    if (code)
        throw runtime_error("Windows could not update wake recovery.");
}
