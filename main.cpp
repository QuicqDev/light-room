#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <gdiplus.h>

#include <algorithm>
#include <bcrypt.h>
#include <commdlg.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tlhelp32.h>
#include <vector>

namespace fs = std::filesystem;
using namespace std;
fs::path exe;
const string names[] = {"Gigabyte GeForce RTX 4070 Ti SUPER AERO OC", "Gigabyte RGB Fusion 2 USB", "Corsair DRAM"};
const wchar_t *labels[] = {L"GPU", L"Z790 headers", L"Dominator"};
const COLORREF palette[] = {RGB(0, 193, 255),  RGB(60, 239, 176),  RGB(177, 137, 255),
                            RGB(255, 161, 64), RGB(255, 255, 255), 0};
HFONT heading;
bool admin()
{
    SID_IDENTIFIER_AUTHORITY a = SECURITY_NT_AUTHORITY;
    PSID s = nullptr;
    BOOL yes = FALSE;
    if (AllocateAndInitializeSid(&a, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &s))
    {
        CheckTokenMembership(nullptr, s, &yes);
        FreeSid(s);
    }
    return yes != FALSE;
}
fs::path currentApp();
DWORD managedServerPid();
void verify()
{
    exe = currentApp().parent_path() / L"OpenRGB" / L"OpenRGB.exe";
    if (!fs::exists(exe))
    {
        wchar_t root[MAX_PATH]{};
        DWORD length = GetEnvironmentVariableW(L"ProgramFiles", root, MAX_PATH);
        if (length && length < MAX_PATH)
            exe = fs::path(root) / L"OpenRGB" / L"OpenRGB.exe";
    }
    ifstream f(exe, ios::binary);
    if (!f)
        throw runtime_error("OpenRGB missing. Run setup or reinstall the MSI.");
    unsigned char b[32768];
    unsigned char hash[32];
    BCRYPT_ALG_HANDLE alg{};
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0))
        throw runtime_error("SHA-256 unavailable.");
    BCRYPT_HASH_HANDLE state{};
    auto rc = BCryptCreateHash(alg, &state, nullptr, 0, nullptr, 0, 0);
    while (!rc && f)
    {
        f.read((char *)b, sizeof b);
        if (f.gcount())
            rc = BCryptHashData(state, b, (ULONG)f.gcount(), 0);
    }
    if (!rc)
        rc = BCryptFinishHash(state, hash, 32, 0);
    if (state)
        BCryptDestroyHash(state);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (!f.eof())
        throw runtime_error("Cannot read OpenRGB.");
    if (rc)
        throw runtime_error("Could not verify OpenRGB.");
    string digest;
    for (auto x : hash)
    {
        char h[3];
        sprintf_s(h, "%02X", x);
        digest += h;
    }
    if (digest != "E26AE71162795A8ABCFB90C05C1572A00BA06CA63B886ACA57392A0138963B1E")
        throw runtime_error("OpenRGB changed. Refresh the detector list and verify the new version before use.");
}
void conflicts()
{
    HANDLE h = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W p{};
    p.dwSize = sizeof p;
    if (h == INVALID_HANDLE_VALUE || !Process32FirstW(h, &p))
    {
        if (h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
        throw runtime_error("Cannot check for other RGB apps.");
    }
    do
    {
        for (auto n : {L"SignalRgb.exe", L"OpenRGB.exe", L"RGBFusion.exe", L"iCUE.exe"})
            if (!_wcsicmp(p.szExeFile, n) &&
                (_wcsicmp(n, L"OpenRGB.exe") || p.th32ProcessID != managedServerPid()))
            {
                CloseHandle(h);
                throw runtime_error("Exit SignalRGB, OpenRGB, RGB Fusion and iCUE first. Leave CAM running.");
            }
    } while (Process32NextW(h, &p));
    CloseHandle(h);
}
string config(int group)
{
    auto r = FindResourceW(nullptr, MAKEINTRESOURCE(1), RT_RCDATA);
    string list((char *)LockResource(LoadResource(nullptr, r)), SizeofResource(nullptr, r));
    istringstream in(list);
    string row;
    string j = R"({"CorsairDominatorSettings":{"model":"CMT"},"Detectors":{"detectors":{)";
    int count = 0, enabled = 0;
    while (getline(in, row))
    {
        if (!row.empty() && row.back() == '\r')
            row.pop_back();
        if (row.empty())
            continue;
        if (count++)
            j += ",";
        bool on = row == names[group];
        enabled += on;
        j += "\"" + row + "\":" + (on ? "true" : "false");
    }
    if (count != 1924 || enabled != 1)
        throw runtime_error("Invalid detector list.");
    return j + "}}}";
}
#include "effects.h"
struct Temp
{
    fs::path dir;
    ~Temp()
    {
        error_code ec;
        fs::remove_all(dir, ec);
    }
};
int run(int group, const wstring &hex)
{
    conflicts();
    wchar_t id[80];
    swprintf_s(id, L"LCR-%lu-%llu-%d", GetCurrentProcessId(), GetTickCount64(), group);
    auto dir = fs::temp_directory_path() / id;
    if (!fs::create_directory(dir))
        throw runtime_error("Cannot create isolated configuration.");
    Temp cleanup{dir};
    ofstream f(dir / L"OpenRGB.json");
    f << config(group);
    f.close();
    if (!f)
        throw runtime_error("Cannot write detector settings.");
    wstring cmd = L"\"" + exe.wstring() + L"\" --noautoconnect --config \"" + dir.wstring() + L"\" --loglevel 4 " +
                  args(group, hex);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi))
        throw runtime_error("Could not start OpenRGB.");
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    int matched = 0;
    if (!fs::exists(dir / L"logs"))
        throw runtime_error("No detection log.");
    for (auto &file : fs::directory_iterator(dir / L"logs"))
    {
        ifstream log(file.path());
        string line;
        while (getline(log, line))
        {
            auto pos = line.find("Registering RGB controller ");
            if (pos == string::npos)
                continue;
            auto name = line.substr(pos + 27);
            if ((group == 0 && name == names[0]) || (group == 1 && name == "Z790 UD AX") ||
                (group == 2 && name == "Corsair Dominator Platinum RGB DDR5"))
                matched++;
            else
                throw runtime_error("Unexpected controller. Check the detector list.");
        }
    }
    if (code && matched)
        throw runtime_error("OpenRGB reported an error. Try Scan devices.");
    return matched;
}
#include "animation.h"
#include "stream.h"
bool startupOn = false;
HWND editorWindow = nullptr;
void updateCasePreview(HWND owner);
void notifyPreview()
{
    if (editorWindow)
        updateCasePreview(editorWindow);
}
#include "picker.h"
// The hidden self-test substitutes both callbacks before exercising Apply.
auto executeGroup = &run;
namespace liveRam {
bool start(HWND, const Lighting &);
bool stop();
bool active();
}
#include "startup.h"
#include "tray.h"
#include "live_ram.h"
void finish(HWND w)
{
    tray::quit(w);
}
auto finishApply = &finish;
#include "controls.h"
#include "case3d.h"
INT_PTR CALLBACK dialog(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_DESTROY || (msg == WM_SHOWWINDOW && !wp))
    {
        closeCasePreview();
        if (msg == WM_DESTROY)
            editorWindow = nullptr;
    }
    if (tray::handle(w, msg, wp, lp))
        return TRUE;
    if (msg == WM_INITDIALOG)
    {
        LOGFONTW lf{};
        GetObjectW((HFONT)SendMessageW(w, WM_GETFONT, 0, 0), sizeof lf, &lf);
        BOOL dark = TRUE;
        DwmSetWindowAttribute(w, 20, &dark, sizeof dark);
        lf.lfWeight = 600;
        bold = CreateFontIndirectW(&lf);
        lf.lfHeight = lf.lfHeight * 17 / 10;
        heading = CreateFontIndirectW(&lf);
        for (int id : {10, 13, 30})
            SendDlgItemMessageW(w, id, WM_SETFONT, (WPARAM)(id == 10 ? heading : bold), TRUE);
        initUi(w);
        for (int id : {60, 61, 62, 63})
            SetWindowSubclass(GetDlgItem(w, id), picker, 1, 0);
        SendDlgItemMessageW(w, 30, EM_SETLIMITTEXT, 6, 0);
        color(w, palette[0]);
        selected[0] = true;
        selected[1] = true;
        if (!testing)
        {
            startupOn = startupEnabled();
            scene = loadScene();
            if (scene.mask)
            {
                for (int g = 0; g < 3; g++)
                    selected[g] = (scene.mask & (1u << g)) != 0;
            }
            wstring options = (wchar_t *)lp;
            if (admin() && options.find(L"/admin ") == 0)
            {
                wistringstream input(options.substr(7));
                Scene pending;
                input >> pending.mask;
                for (auto &l : pending.device)
                    input >> l.primary >> l.secondary >> l.mode >> l.speed;
                if (input && readRam(input, pending) && pending.valid())
                {
                    scene = pending;
                    for (int g = 0; g < 3; g++)
                        selected[g] = (pending.mask & (1u << g)) != 0;
                    selected[2] = true;
                }
            }
            if (admin())
                ShowWindow(GetDlgItem(w, 51), SW_HIDE);
            if (startupOn)
                SetDlgItemTextW(w, 50, (restoreSummary(false) + L"    |    " + restoreSummary(true)).c_str());
        }
        showScene(w);
        editorWindow = w;
        tray::init(w);
        return TRUE;
    }
    if (msg == WM_CTLCOLORDLG)
        return (INT_PTR)background;
    if (msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLOREDIT)
    {
        HDC dc = (HDC)wp;
        int id = GetDlgCtrlID((HWND)lp);
        SetBkColor(dc, bg);
        SetTextColor(dc, id == 14 || id == 50 || id == 11 || id == 12 ? muted : ink);
        return (INT_PTR)background;
    }
    if (msg == WM_DRAWITEM)
    {
        drawButton(w, *(DRAWITEMSTRUCT *)lp);
        return TRUE;
    }
    if (msg != WM_COMMAND)
        return FALSE;
    int i = LOWORD(wp);
    if (i == IDCANCEL)
    {
        tray::quit(w);
        return TRUE;
    }
    if (i >= 20 && i <= 25)
    {
        color(w, palette[i - 20]);
        if (i == 25 && selection())
        {
            for (int g = 0; g < 3; ++g)
                if (selected[g])
                    scene.device[g].mode = 0;
            showScene(w);
        }
        return TRUE;
    }
    if (i >= 40 && i <= 42)
    {
        selected[i - 40] = !selected[i - 40];
        showScene(w);
        return TRUE;
    }
    if (i == 30 && HIWORD(wp) == EN_CHANGE && !syncing)
    {
        wchar_t hex[8];
        GetDlgItemTextW(w, 30, hex, 8);
        if (wcslen(hex) == 6 && wcsspn(hex, L"0123456789abcdefABCDEF") == 6)
        {
            auto rgb = wcstoul(hex, nullptr, 16);
            color(w, RGB(rgb >> 16, (rgb >> 8) & 255, rgb & 255), false);
        }
        return TRUE;
    }
    if (i == 76)
    {
        openCasePreview(w);
        return TRUE;
    }
    if (i >= 70 && i <= 75)
    {
        try
        {
            effectMenu(w, i);
        }
        catch (const exception &e)
        {
            SetDlgItemTextA(w, 50, e.what());
        }
        return TRUE;
    }
    if (i == 53)
    {
        if (testing)
            return TRUE;
        try
        {
            setStartup(!startupOn);
            InvalidateRect(GetDlgItem(w, 53), nullptr, FALSE);
            SetDlgItemTextW(w, 50,
                            startupOn ? L"Restore on sign-in and wake. RAM requires approval."
                                      : L"Automatic restore is off.");
        }
        catch (const exception &e)
        {
            SetDlgItemTextA(w, 50, e.what());
        }
        return TRUE;
    }
    if (i == 51)
    {
        wchar_t path[MAX_PATH], hex[8];
        GetDlgItemTextW(w, 30, hex, 8);
        wstring param = L"/admin ";
        if (wcslen(hex) != 6 || wcsspn(hex, L"0123456789abcdefABCDEF") != 6)
        {
            SetDlgItemTextW(w, 50, L"Enter six hex digits first.");
            return TRUE;
        }
        param += to_wstring(selection());
        for (const auto &l : scene.device)
            param += L" " + to_wstring(l.primary) + L" " + to_wstring(l.secondary) + L" " + to_wstring(l.mode) + L" " +
                     to_wstring(l.speed);
        param += ramParams(scene);
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        if ((INT_PTR)ShellExecuteW(w, L"runas", path, param.c_str(), nullptr, SW_SHOWNORMAL) > 32)
            tray::quit(w);
        return TRUE;
    }
    if (i != IDOK && i != 52 && i != 32)
        return FALSE;
    try
    {
        bool scan = i == 32;
        wchar_t hex[8];
        GetDlgItemTextW(w, 30, hex, 8);
        if (!scan)
        {
            if (wcslen(hex) != 6)
                throw runtime_error("Enter six hex digits.");
            args(0, hex);
        }
        SetDlgItemTextW(w, 50, scan ? L"Checking controllers..." : L"Applying color...");
        UpdateWindow(w);
        if (!testing)
            verify();
        bool animate = !scan && selected[2] && streamed(scene.device[2].mode) && !testing;
        bool requestRam = !scan && selected[2] && !animate && !admin() && !testing;
        if (!testing && !scan && selected[2] && !animate && !requestRam && !liveRam::stop())
            throw runtime_error("Cannot stop the previous animation. Close the other controller first.");
        if (requestRam)
        {
            const auto &l = scene.device[2];
            wstring parameters = L"/apply-ram " + to_wstring(l.primary) + L" " + to_wstring(l.secondary) +
                                 L" " + to_wstring(l.mode) + L" " + to_wstring(l.speed);
            parameters += ramParams(scene);
            if (elevatedRam(w, parameters))
                throw runtime_error("RAM approval declined or write failed. Try Restart as admin and Scan devices.");
        }
        wstring report;
        bool ok = true;
        for (int g = 0; g < 3; ++g)
        {
            if (!scan && !selected[g])
                continue;
            if (g == 2 && animate && !liveRam::start(w, scene.device[2]))
                throw runtime_error("RAM stream failed. Check approval, PawnIO and both sticks.");
            bool sent = g == 2 && (requestRam || animate || (!testing && scan && liveRam::active()));
            int n = sent ? 2 : executeGroup(g, L"");
            if (!sent && !scan && n == (g == 2 ? 2 : 1))
                n = executeGroup(g, hexOf(scene.device[g].primary));
            if (!report.empty())
                report += L"   |   ";
            report += labels[g];
            report += L" ";
            if (g == 2 && !admin() && !n)
                report += L"needs admin";
            else if (g == 2)
                report += (animate || (scan && sent)) ? L"streaming" : to_wstring(n) + L"/2";
            else
                report += n ? (scan ? L"found" : L"sent") : L"missing";
            ok &= n == (g == 2 ? 2 : 1);
        }
        if (report.empty())
            throw runtime_error("Select at least one lighting group.");
        if (!scan && ok && !testing)
        {
            auto saved = loadScene();
            for (int g = 0; g < 3; g++)
                if (selected[g])
                    saved.device[g] = scene.device[g];
            if (selected[2])
                copyRam(saved, scene);
            saved.mask |= selection();
            saveScene(saved);
        }
        if (!scan && ok)
            report = L"Applied    /    " + report;
        SetDlgItemTextW(w, 50, report.c_str());
        if (i == 52 && ok)
        {
            if (!testing && liveRam::active())
            {
                if (tray::installed)
                    ShowWindow(w, SW_HIDE);
                else
                    ShowWindow(w, SW_MINIMIZE);
            }
            else
                finishApply(w);
        }
    }
    catch (const exception &e)
    {
        SetDlgItemTextA(w, 50, e.what());
    }
    return TRUE;
}
int selftest(HINSTANCE instance)
{
    testing = true;
    startupOn = true;
    try
    {
        for (int g = 0; g < 3; g++)
        {
            auto j = config(g);
            if (j.find(":true") != j.rfind(":true") || j.find("NZXT Kraken X3 Series\":false") == string::npos)
                return 20;
            if (args(g, L"") != L"--list-detailed" || args(g, L"00C1FF").find(L"-c 00C1FF") == wstring::npos)
                return 21;
        }
        try
        {
            args(0, L"badarg");
            return 22;
        }
        catch (const exception &)
        {
        }
        HWND test = CreateDialogParamW(instance, MAKEINTRESOURCE(1), nullptr, dialog, (LPARAM)L"");
        if (!test || !selected[0] || !selected[1])
            return 24;
        if (!SendMessageW(test, WM_GETICON, ICON_SMALL, 0) || !SendMessageW(test, WM_GETICON, ICON_BIG, 0))
            return 46;
        RamDraft draft{scene};
        RamTemplate layout;
        HWND editor = CreateDialogIndirectParamW(instance, &layout.dialog, test, ramDialog, (LPARAM)&draft);
        if (!editor || !GetDlgItem(editor, 100) || !GetDlgItem(editor, 123))
            return 47;
        SendMessageW(editor, WM_COMMAND, 14, 0);
        if (!draft.data.ram[0][0] || draft.data.ram[0][0] != draft.data.ram[1][11])
            return 48;
        SendMessageW(editor, WM_COMMAND, 12, 0);
        if (draft.data.ram[0][0] != draft.data.ram[1][0] || scene.ram[0][0])
            return 49;
        SendMessageW(editor, WM_COMMAND, 13, 0);
        if (draft.data.ram[0][0] != draft.data.ram[1][11])
            return 50;
        DestroyWindow(editor);
#ifdef QA_RENDER
        RECT bounds;
        GetClientRect(test, &bounds);
        int width = bounds.right, height = bounds.bottom;
        HDC dc = CreateCompatibleDC(nullptr);
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
        void *bits;
        HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        auto old = SelectObject(dc, bmp);
        FillRect(dc, &bounds, background);
        for (HWND child = GetWindow(test, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        {
            if (!(GetWindowLong(child, GWL_STYLE) & WS_VISIBLE))
                continue;
            RECT rect;
            GetWindowRect(child, &rect);
            MapWindowPoints(nullptr, test, (POINT *)&rect, 2);
            int saved = SaveDC(dc);
            SetViewportOrgEx(dc, rect.left, rect.top, nullptr);
            SendMessageW(child, WM_PRINTCLIENT, (WPARAM)dc, PRF_CLIENT | PRF_ERASEBKGND);
            RestoreDC(dc, saved);
        }
        GdiFlush();
        ofstream out("qa.raw", ios::binary);
        out.write((char *)&width, 4);
        out.write((char *)&height, 4);
        out.write((char *)bits, width * height * 4);
        out.close();
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
#endif
        wchar_t value[8];
        SendMessageW(test, WM_COMMAND, 21, 0);
        GetDlgItemTextW(test, 30, value, 8);
        if (wstring(value) != L"3CEFB0")
            return 25;
        selected[2] = true;
        scene.device[2].mode = 3;
        SendMessageW(test, WM_COMMAND, 25, 0);
        if (scene.device[2].mode || scene.device[2].primary)
            return 43;
        selected[2] = false;
        GetDlgItemTextW(test, 30, value, 8);
        if (wstring(value) != L"000000")
            return 26;
        SetDlgItemTextW(test, 30, L"FF00FF");
        if (hsv(hue, sat, val) != RGB(255, 0, 255))
            return 27;
        SendDlgItemMessageW(test, 61, WM_KEYDOWN, VK_LEFT, 0);
        if (abs(sat - .99) > .0001)
            return 28;
        SendDlgItemMessageW(test, 62, WM_KEYDOWN, VK_LEFT, 0);
        if (abs(val - .99) > .0001)
            return 29;
        double beforeHue = hue;
        SendDlgItemMessageW(test, 60, WM_KEYDOWN, VK_RIGHT, 0);
        if (abs(hue - beforeHue - 1) > .001 || abs(sat - .99) > .001 || abs(val - .99) > .001)
            return 34;
        for (int g = 0; g < 3; g++)
            for (DWORD m = 0; m < effects[g].size(); m++)
            {
                scene.device[g].mode = m;
                if (g == 2 && streamed(m))
                {
                    auto l = scene.device[2];
                    if (!previewAnimated() || previewColor(2, 1, 2, .9) != animationColor(l, 1, 2, .9))
                        return 51;
                    bool changed = false;
                    for (int n = 0; n < 12; ++n)
                        changed |= animationColor(l, 0, n, 0.) != animationColor(l, 0, n, 1.5);
                    if (!changed)
                        return 52;
                    try { args(g, L"112233"); return 53; }
                    catch (const runtime_error &) {}
                    continue;
                }
                auto cmd = args(g, L"112233");
                auto effect = effects[g][m];
                if (cmd.find(effect.name) == wstring::npos ||
                    (cmd.find(L" -c ") != wstring::npos) != (effect.colors > 0) ||
                    (cmd.find(L",B189FF") != wstring::npos) != (effect.colors == 2))
                    return 38;
            }
        scene = Scene{};
        if (args(2, L"000000") != LR"(-d 0 -m "Direct" -c 000000 -d 1 -m "Direct" -c 000000)")
            return 42;
        scene.device[2].mode = customRamMode;
        scene.ram[0][0] = 0x102030;
        scene.ram[1][11] = 0xabcdef;
        auto sections = args(2, L"000000");
        if (sections.find(L"-d 0 -m \"Direct\" -c 102030,") != 0 ||
            sections.find(L" -d 1 -m \"Direct\" -c 000000,") == wstring::npos ||
            sections.substr(sections.size() - 6) != L"ABCDEF" || count(sections.begin(), sections.end(), L',') != 22)
            return 44;
        Scene decoded;
        decoded.device[2].mode = customRamMode;
        wistringstream values(ramParams(scene)), truncated(L"1 2"), overflow(L"16777216");
        if (!readRam(values, decoded) || ramParams(decoded) != ramParams(scene) ||
            readRam(truncated, decoded) || readRam(overflow, decoded))
            return 45;
        scene.device[2].mode = 99;
        if (scene.valid())
            return 40;
        scene = Scene{};
        scene.device[2].mode = 4;
        scene.device[2].secondary = 0x123456;
        if (args(2, L"ABCDEF") != LR"(-d 0 -m "Color Wave" -c ABCDEF,123456 -s 50 -d 1 -m "Color Wave" -c ABCDEF,123456 -s 50)")
            return 41;
        scene = Scene{};
        selected[0] = true;
        selected[1] = selected[2] = false;
        color(test, RGB(255, 0, 0));
        if (scene.device[0].primary != 0xff0000 || scene.device[1].primary != 0x00c1ff)
            return 39;
        static int writes = 0, closes = 0;
        executeGroup = [](int group, const wstring &hex) {
            if (group != 0)
                return 0;
            if (!hex.empty())
                ++writes;
            return 1;
        };
        if (restoreGroups(0) || restoreGroups(0xFF123456) || writes)
            return 35;
        for (DWORD mask = 1; mask <= 7; mask++)
        {
            auto p = unpackProfile(packProfile(L"000000", mask));
            if (p.hex != L"000000" || p.mask != mask)
                return 36;
        }
        if (restoreGroups(3) != 2 || writes != 1)
            return 37;
        writes = 0;
        finishApply = [](HWND) { ++closes; };
        selected[0] = true;
        selected[1] = selected[2] = false;
        SendMessageW(test, WM_COMMAND, IDOK, 0);
        if (writes != 1 || closes != 0)
            return 31;
        SendMessageW(test, WM_COMMAND, 52, 0);
        if (writes != 2 || closes != 1)
            return 32;
        SendMessageW(test, WM_COMMAND, 41, 0);
        SendMessageW(test, WM_COMMAND, 52, 0);
        if (writes != 3 || closes != 1)
            return 33;
        SendMessageW(test, WM_COMMAND, 40, 0);
        SendMessageW(test, WM_COMMAND, 41, 0);
        SendMessageW(test, WM_COMMAND, IDOK, 0);
        if (!IsWindow(test))
            return 30;
        DestroyWindow(test);
        DeleteObject(heading);
        return 0;
    }
    catch (...)
    {
        return 23;
    }
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR arg, int)
{
    wstring option(arg);
    if (option == L"/enable" || option == L"/disable" || option == L"/startup-status")
    {
        try
        {
            if (option == L"/startup-status")
                return startupEnabled() ? 0 : 1;
            setStartup(option == L"/enable");
            return 0;
        }
        catch (...)
        {
            return 12;
        }
    }
    if (option.find(L"/animate ") == 0)
    {
        try { return liveRam::helper(option.substr(9)); }
        catch (...) { return 4; }
    }
    if (option.find(L"/apply-ram ") == 0)
    {
        try
        {
            wistringstream input(option.substr(11));
            auto &l = scene.device[2];
            if (!admin() || !(input >> l.primary >> l.secondary >> l.mode >> l.speed) ||
                !readRam(input, scene) || !scene.valid())
                return 4;
            verify();
            if (streamed(l.mode) || !liveRam::stop())
                return 4;
            return restoreGroups(4);
        }
        catch (...)
        {
            return 16;
        }
    }
    if (option == L"/restore-ram")
    {
        try
        {
            return restoreAtLogin(true);
        }
        catch (...)
        {
            return 16;
        }
    }
    SetProcessDPIAware();
    Gdiplus::GdiplusStartupInput startup;
    ULONG_PTR token;
    if (Gdiplus::GdiplusStartup(&token, &startup, nullptr) != Gdiplus::Ok)
        return 17;
    struct Cleanup
    {
        ULONG_PTR token;
        ~Cleanup()
        {
            DeleteObject(bold);
            DeleteObject(background);
            Gdiplus::GdiplusShutdown(token);
        }
    } cleanup{token};
    if (wstring(arg) == L"/selftest")
        return selftest(instance);
    bool waking = option == L"/wake";
    if (option == L"/restore" || waking)
    {
        const auto saved = loadScene();
        if (!admin() && (!waking || (startupEnabled() && (saved.mask & 4) && streamed(saved.device[2].mode))))
            tray::startSilent();
        HANDLE recovery = CreateMutexW(nullptr, FALSE, L"Local\\LightControlRoom.Recovery");
        if (!recovery || GetLastError() == ERROR_ALREADY_EXISTS)
            return 10;
        try
        {
            if (!loadScene().mask || (waking && !startupEnabled()))
                return 0;
            if (!waking)
                Sleep(5000);
            int status = restoreAtLogin(false);
            recordRestore(waking, status);
            return status;
        }
        catch (...)
        {
            try
            {
                recordRestore(waking, 16);
            }
            catch (...)
            {
            }
            return 16;
        }
    }
    if (wstring(arg) == L"/scan")
    {
        try
        {
            verify();
            int mask = 0;
            for (int g = 0; g < 3; g++)
                if (run(g, L"") == (g == 2 ? 2 : 1))
                    mask |= 1 << g;
            return mask;
        }
        catch (...)
        {
            return 16;
        }
    }
    tray::silent = option == L"/tray";
    if (tray::silent && admin())
        return 4;
    if (!admin())
    {
        int launch = tray::beginLaunch();
        if (launch != -1)
        {
            tray::releaseGate();
            return launch;
        }
    }
    INT_PTR result = 0;
    if (tray::silent)
    {
        // A modeless dialog stays hidden until the first explicit open.
        HWND w = CreateDialogParamW(instance, MAKEINTRESOURCE(1), nullptr, dialog, (LPARAM)arg);
        if (!w)
            result = -1;
        MSG msg{};
        while (w && GetMessageW(&msg, nullptr, 0, 0) > 0)
            if (!IsDialogMessageW(w, &msg))
            {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
    }
    else
        result = DialogBoxParamW(instance, MAKEINTRESOURCE(1), nullptr, dialog, (LPARAM)arg);
    tray::releaseGate();
    DeleteObject(heading);
    return (int)result;
}
