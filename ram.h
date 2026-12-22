#pragma once

// This dialog edits a private draft. Only the main Apply action sends it.
struct RamDraft
{
    Scene data;
};

// Use the same wheel, sliders and hex input as the main window. While the
// modal picker is open, loading suppresses writes to the main scene.
INT_PTR CALLBACK ledDialog(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_INITDIALOG)
    {
        BOOL dark = TRUE;
        DwmSetWindowAttribute(w, 20, &dark, sizeof dark);
        initUi(w);
        for (int id : {60, 61, 62, 63})
            SetWindowSubclass(GetDlgItem(w, id), picker, 1, 0);
        SendDlgItemMessageW(w, 30, WM_SETFONT, (WPARAM)bold, FALSE);
        SendDlgItemMessageW(w, 30, EM_SETLIMITTEXT, 6, 0);
        color(w, RGB(lp >> 16, lp >> 8, lp));
        return TRUE;
    }
    if (msg == WM_CTLCOLORDLG || msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLOREDIT)
    {
        SetBkColor((HDC)wp, bg);
        SetTextColor((HDC)wp, msg == WM_CTLCOLOREDIT ? ink : muted);
        return (INT_PTR)background;
    }
    if (msg == WM_DRAWITEM)
    {
        drawButton(w, *(DRAWITEMSTRUCT *)lp);
        return TRUE;
    }
    if (msg != WM_COMMAND)
        return FALSE;
    int id = LOWORD(wp);
    if (id == IDOK || id == IDCANCEL)
        return EndDialog(w, id);
    if (id >= 20 && id <= 25)
        color(w, palette[id - 20]);
    if (id == 30 && HIWORD(wp) == EN_CHANGE)
    {
        wchar_t hex[8]{};
        GetDlgItemTextW(w, 30, hex, 8);
        bool valid = wcslen(hex) == 6 && wcsspn(hex, L"0123456789ABCDEFabcdef") == 6;
        EnableWindow(GetDlgItem(w, IDOK), valid);
        if (valid && !syncing)
        {
            auto rgb = wcstoul(hex, nullptr, 16);
            color(w, RGB(rgb >> 16, rgb >> 8, rgb), false);
        }
    }
    return TRUE;
}
bool pickLed(HWND owner, DWORD &rgb)
{
    double oldHue = hue, oldSat = sat, oldVal = val;
    bool oldLoading = loading;
    loading = true;
    auto result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(3), owner, ledDialog, rgb);
    auto c = hsv(hue, sat, val);
    hue = oldHue;
    sat = oldSat;
    val = oldVal;
    loading = oldLoading;
    if (result != IDOK)
        return false;
    rgb = RGB(GetBValue(c), GetGValue(c), GetRValue(c));
    return true;
}

INT_PTR CALLBACK ramDialog(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    auto draft = reinterpret_cast<RamDraft *>(GetWindowLongPtrW(w, DWLP_USER));
    if (msg == WM_INITDIALOG)
    {
        SetWindowLongPtrW(w, DWLP_USER, lp);
        SetWindowTextW(w, L"Custom RAM lighting");
        SendMessageW(w, WM_SETFONT, SendMessageW(GetParent(w), WM_GETFONT, 0, 0), FALSE);
        SendMessageW(w, WM_SETICON, ICON_SMALL, SendMessageW(GetParent(w), WM_GETICON, ICON_SMALL, 0));
        BOOL dark = TRUE;
        DwmSetWindowAttribute(w, 20, &dark, sizeof dark);
        auto scale = [dpi = GetDpiForWindow(w)](int n) { return MulDiv(n, dpi, 96); };
        RECT frame{}, client{}, parent{};
        GetWindowRect(w, &frame);
        GetClientRect(w, &client);
        GetWindowRect(GetParent(w), &parent);
        int width = scale(640) + frame.right - frame.left - client.right;
        int height = scale(282) + frame.bottom - frame.top - client.bottom;
        SetWindowPos(w, nullptr, (parent.left + parent.right - width) / 2,
                     (parent.top + parent.bottom - height) / 2, width, height, SWP_NOZORDER);
        auto add = [&](int id, const wstring &title, int x, int y, int widthPx, int heightPx) {
            HWND child = CreateWindowExW(0, id ? L"BUTTON" : L"STATIC", title.c_str(),
                WS_CHILD | WS_VISIBLE | (id ? WS_TABSTOP | BS_OWNERDRAW : SS_CENTERIMAGE),
                scale(x), scale(y), scale(widthPx), scale(heightPx), w, (HMENU)(INT_PTR)id,
                GetModuleHandleW(nullptr), nullptr);
            SendMessageW(child, WM_SETFONT, (WPARAM)bold, FALSE);
        };
        add(0, L"Select an LED to edit its color. Numbers follow OpenRGB order.", 18, 10, 606, 30);
        for (int i = 0; i < 2; ++i)
        {
            add(0, L"DIMM " + to_wstring(i + 1), 18, 52 + i * 54, 64, 44);
            for (int j = 0; j < 12; ++j)
                add(100 + i * 12 + j, to_wstring(j + 1), 84 + j * 45, 52 + i * 54, 42, 44);
        }
        add(10, L"Fill 1", 18, 168, 82, 36);
        add(11, L"Fill 2", 108, 168, 82, 36);
        add(12, L"Copy 1 to 2", 198, 168, 118, 36);
        add(13, L"Mirror 1 to 2", 324, 168, 126, 36);
        add(14, L"Static spectrum", 458, 168, 163, 36);
        add(IDCANCEL, L"Cancel", 364, 226, 100, 38);
        add(IDOK, L"Use preview", 472, 226, 149, 38);
        initUi(w);
        return TRUE;
    }
    if (msg == WM_CTLCOLORDLG || msg == WM_CTLCOLORSTATIC)
    {
        SetBkColor((HDC)wp, bg);
        SetTextColor((HDC)wp, muted);
        return (INT_PTR)background;
    }
    if (!draft)
        return FALSE;
    auto &leds = draft->data.ram;
    if (msg == WM_DRAWITEM)
    {
        auto &d = *reinterpret_cast<DRAWITEMSTRUCT *>(lp);
        if (d.CtlID < 100)
            drawButton(w, d);
        else
        {
            int n = int(d.CtlID) - 100;
            DWORD rgb = leds[n / 12][n % 12];
            COLORREF c = RGB(rgb >> 16, rgb >> 8, rgb);
            RECT r = d.rcItem;
            FillRect(d.hDC, &r, background);
            box(d.hDC, 0, 0, r.right, r.bottom, MulDiv(7, GetDpiForWindow(w), 96), c,
                GetPropW(d.hwndItem, L"LCR.hot") ? ink : outline);
            bool bright = 299 * GetRValue(c) + 587 * GetGValue(c) + 114 * GetBValue(c) > 135000;
            label(d.hDC, r, to_wstring(n % 12 + 1), bright ? RGB(0,0,0) : RGB(255,255,255), bold, DT_CENTER);
            if (d.itemState & ODS_FOCUS)
            {
                InflateRect(&r, -3, -3);
                DrawFocusRect(d.hDC, &r);
            }
        }
        return TRUE;
    }
    if (msg != WM_COMMAND || HIWORD(wp) != BN_CLICKED)
        return FALSE;
    int id = LOWORD(wp);
    if (id == IDOK || id == IDCANCEL)
        return EndDialog(w, id);
    if ((id >= 100 && id < 124) || id == 10 || id == 11)
    {
        int n = id >= 100 ? id - 100 : (id - 10) * 12;
        auto &rgb = leds[n / 12][n % 12];
        if (!pickLed(w, rgb))
            return TRUE;
        if (id < 100)
            fill_n(leds[n / 12], 12, rgb);
    }
    else if (id == 12)
        copy_n(leds[0], 12, leds[1]);
    else if (id == 13)
        reverse_copy(leds[0], leds[0] + 12, leds[1]);
    else if (id == 14)
        for (int i = 0; i < 12; ++i)
        {
            COLORREF c = hsv(i * 30., .92, 1.);
            leds[0][i] = leds[1][11 - i] = RGB(GetBValue(c), GetGValue(c), GetRValue(c));
        }
    RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    return TRUE;
}

struct alignas(4) RamTemplate
{
    DLGTEMPLATE dialog{};
    WORD menu{}, windowClass{}, title{};
    RamTemplate() { dialog.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME; }
};

bool editRam(HWND owner)
{
    RamDraft draft{scene};
    if (scene.device[2].mode != customRamMode)
        for (auto &stick : draft.data.ram)
            fill_n(stick, 12, scene.device[2].primary);
    RamTemplate layout;
    auto result = DialogBoxIndirectParamW(GetModuleHandleW(nullptr), &layout.dialog, owner, ramDialog, (LPARAM)&draft);
    if (result == -1)
        SetDlgItemTextW(owner, 50, L"Could not open the RAM editor.");
    if (result != IDOK)
        return false;
    copyRam(scene, draft.data);
    scene.device[2].mode = customRamMode;
    selected[2] = true;
    SetDlgItemTextW(owner, 50, L"Custom RAM preview ready. Apply to send both rows.");
    return true;
}
