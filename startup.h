#pragma once
#include "wake.h"
constexpr wchar_t settings[] = L"Software\\LightControlRoom";
bool testing = false;
DWORD readSetting(const wchar_t *name)
{
    DWORD value = 0, n = sizeof value;
    return RegGetValueW(HKEY_CURRENT_USER, settings, name, RRF_RT_REG_DWORD, nullptr, &value, &n) == ERROR_SUCCESS
               ? value
               : 0;
}
void writeSetting(const wchar_t *name, DWORD value)
{
    if (RegSetKeyValueW(HKEY_CURRENT_USER, settings, name, REG_DWORD, &value, sizeof value) != ERROR_SUCCESS)
        throw runtime_error("Could not save lighting preferences.");
}
struct Profile
{
    DWORD mask;
    wstring hex;
};
DWORD packProfile(const wchar_t *hex, DWORD mask)
{
    if (!mask || mask > 7 || wcslen(hex) != 6 || wcsspn(hex, L"0123456789abcdefABCDEF") != 6)
        throw runtime_error("Invalid lighting profile.");
    return (mask << 24) | wcstoul(hex, nullptr, 16);
}
Profile unpackProfile(DWORD data)
{
    wchar_t value[8];
    swprintf_s(value, L"%06X", data & 0xffffff);
    return {(data >> 24) <= 7 ? (data >> 24) : 0, value};
}
Scene loadScene()
{
    Scene result;
    DWORD size = sizeof result;
    if (RegGetValueW(HKEY_CURRENT_USER, settings, L"SceneV2", RRF_RT_REG_BINARY, nullptr, &result, &size) ==
            ERROR_SUCCESS &&
        size == sizeof result && result.valid())
        return result;
    // SceneV1 ends immediately before the two per-DIMM color arrays.
    static_assert(offsetof(Scene, ram) == 13 * sizeof(DWORD), "SceneV1 layout changed");
    result = Scene{};
    size = offsetof(Scene, ram);
    if (RegGetValueW(HKEY_CURRENT_USER, settings, L"SceneV1", RRF_RT_REG_BINARY, nullptr, &result, &size) ==
            ERROR_SUCCESS &&
        size == offsetof(Scene, ram) && result.valid() && result.device[2].mode < customRamMode)
        return result;
    auto legacy = readSetting(L"Profile");
    result = Scene{};
    result.mask = unpackProfile(legacy).mask;
    if (result.mask)
        for (auto &light : result.device)
            light.primary = legacy & 0xffffff;
    return result;
}
void saveScene(const Scene &saved)
{
    if (!saved.valid() ||
        RegSetKeyValueW(HKEY_CURRENT_USER, settings, L"SceneV2", REG_BINARY, &saved, sizeof saved) != ERROR_SUCCESS)
        throw runtime_error("Color sent but the scene could not be saved.");
}
int restoreGroups(DWORD mask)
{
    if (mask > 7 || !scene.valid())
        return 0;
    int failed = 0;
    for (int g = 0; g < 3; g++)
        if (mask & (1u << g))
        {
            int expected = g == 2 ? 2 : 1;
            try
            {
                if ((g == 2 && !admin() && !testing) || executeGroup(g, L"") != expected ||
                    executeGroup(g, hexOf(scene.device[g].primary)) != expected)
                    failed |= 1 << g;
            }
            catch (...)
            {
                failed |= 1 << g;
            }
        }
    return failed;
}
fs::path currentApp()
{
    wchar_t path[MAX_PATH];
    auto n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!n || n >= MAX_PATH)
        throw runtime_error("Application path is too long.");
    return path;
}

constexpr wchar_t runKey[] = LR"(Software\Microsoft\Windows\CurrentVersion\Run)";
constexpr wchar_t runName[] = L"LightControlRoom";
wstring startupCommand()
{
    return L"\"" + currentApp().wstring() + L"\" /restore";
}
bool startupEnabled()
{
    wchar_t command[1024] = {};
    DWORD n = sizeof command;
    return RegGetValueW(HKEY_CURRENT_USER, runKey, runName, RRF_RT_REG_SZ, nullptr, command, &n) == ERROR_SUCCESS &&
           startupCommand() == command;
}
void setStartup(bool enable)
{
    auto command = startupCommand();
    if (command.size() >= 260)
        throw runtime_error("Choose a shorter project path to enable startup.");
    if (!enable && !startupEnabled())
        return;
    setWakeTask(enable);
    LSTATUS result = enable ? RegSetKeyValueW(HKEY_CURRENT_USER, runKey, runName, REG_SZ, command.c_str(),
                                              DWORD((command.size() + 1) * sizeof(wchar_t)))
                            : RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, runName);
    if (result != ERROR_SUCCESS || startupEnabled() != enable)
        throw runtime_error("Could not update Windows startup.");
    startupOn = enable;
}
int elevatedRam(HWND owner, const wstring &parameters)
{
    auto app = currentApp().wstring();
    SHELLEXECUTEINFOW sh{};
    sh.cbSize = sizeof sh;
    sh.lpFile = app.c_str();
    sh.lpVerb = L"runas";
    sh.lpParameters = parameters.c_str();
    sh.hwnd = owner;
    sh.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    sh.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sh) || !sh.hProcess)
        return 4;
    WaitForSingleObject(sh.hProcess, INFINITE);
    DWORD code = 4;
    GetExitCodeProcess(sh.hProcess, &code);
    CloseHandle(sh.hProcess);
    return code ? 4 : 0;
}

void recordRestore(bool waking, DWORD status)
{
    writeSetting(waking ? L"LastWake" : L"LastRestore", status);
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t stamp[40];
    swprintf_s(stamp, L"%04u-%02u-%02u %02u:%02u", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute);
    RegSetKeyValueW(HKEY_CURRENT_USER, settings, waking ? L"WakeTime" : L"RestoreTime", REG_SZ, stamp,
                    DWORD((wcslen(stamp) + 1) * sizeof(wchar_t)));
}
wstring restoreSummary(bool waking)
{
    DWORD result = 0, size = sizeof result;
    wstring label = waking ? L"Wake " : L"Sign-in ";
    if (RegGetValueW(HKEY_CURRENT_USER, settings, waking ? L"LastWake" : L"LastRestore",
                     RRF_RT_REG_DWORD, nullptr, &result, &size) != ERROR_SUCCESS)
        return label + L"pending";
    wchar_t stamp[40]{};
    size = sizeof stamp;
    if (RegGetValueW(HKEY_CURRENT_USER, settings, waking ? L"WakeTime" : L"RestoreTime",
                     RRF_RT_REG_SZ, nullptr, stamp, &size) == ERROR_SUCCESS)
        label += wstring(stamp) + L" ";
    return label + (result == 0 ? L"OK" : result == 4 ? L"RAM failed" : L"failed");
}
int restoreAtLogin(bool ramOnly)
{
    scene = loadScene();
    if (!scene.mask)
        return 0;
    if (ramOnly && (!admin() || !(scene.mask & 4)))
        return 4;
    verify();
    conflicts();
    DWORD mask = ramOnly ? 4 : scene.mask;
    const bool animate = (mask & 4) && streamed(scene.device[2].mode);
    if (animate)
        mask &= ~4u;
    else if ((mask & 4) && !liveRam::stop())
        return 4 | restoreGroups(mask & 3);
    bool elevate = !admin() && (mask & 4);
    int failed = restoreGroups(elevate ? mask & 3 : mask);
    if (failed)
    {
        Sleep(3000);
        failed = restoreGroups(failed);
    }
    if (animate)
        return failed | (liveRam::start(nullptr, scene.device[2]) ? 0 : 4);
    if (!elevate)
        return failed;
    return failed | elevatedRam(nullptr, L"/restore-ram");
}
