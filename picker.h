#pragma once
#include <cmath>
#include <commctrl.h>
#include <dwmapi.h>
#include <gdiplus.h>
#include <windowsx.h>
#pragma comment(lib, "gdiplus.lib")
constexpr COLORREF bg = RGB(16, 18, 24), panel = RGB(30, 34, 44), ink = RGB(244, 246, 252),
                   muted = RGB(171, 181, 201), accent = RGB(117, 232, 208),
                   outline = RGB(53, 60, 75), hoverFill = RGB(45, 53, 68);
HBRUSH background = CreateSolidBrush(bg);
HFONT bold;
double hue = 0, sat = 1, val = 1;
bool loading = false;
bool syncing = false, selected[3] = {true, true, false};
constexpr double rad = 3.141592653589793 / 180;
double unit(double x)
{
    return clamp(x, 0., 1.);
}
COLORREF hsv(double h, double s, double v)
{
    auto channel = [&](double n) {
        double k = fmod(n + h / 60., 6.);
        return int(round(255 * v * (1 - s * clamp((min)(k, 4. - k), 0., 1.))));
    };
    return RGB(channel(5), channel(3), channel(1));
}
void refresh(HWND w, bool write = true)
{
    if (write)
    {
        auto c = hsv(hue, sat, val);
        wchar_t t[8];
        swprintf_s(t, L"%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c));
        syncing = true;
        SetDlgItemTextW(w, 30, t);
        syncing = false;
    }
    if (!loading)
    {
        auto c = hsv(hue, sat, val);
        for (int g = 0; g < 3; g++)
            if (selected[g])
            {
                scene.device[g].primary = (DWORD(GetRValue(c)) << 16) | (DWORD(GetGValue(c)) << 8) | GetBValue(c);
                InvalidateRect(GetDlgItem(w, 40 + g), nullptr, FALSE);
            }
    }
    if (!loading)
        notifyPreview();
    for (int id : {60, 61, 62, 63, 20, 21, 22, 23, 24, 25})
        InvalidateRect(GetDlgItem(w, id), nullptr, FALSE);
}
void color(HWND w, COLORREF c, bool write = true)
{
    double r = GetRValue(c) / 255., g = GetGValue(c) / 255., b = GetBValue(c) / 255.;
    val = (max)({r, g, b});
    double d = val - (min)({r, g, b});
    if (val > 0)
        sat = d / val;
    if (d > 0)
        hue = fmod(360 + 60 * (val == r ? (g - b) / d : val == g ? 2 + (b - r) / d : 4 + (r - g) / d), 360.);
    refresh(w, write);
}
void box(HDC dc, int x, int y, int width, int height, int radius, COLORREF fill, COLORREF border)
{
    using namespace Gdiplus;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    GraphicsPath p;
    int d = (min)({radius * 2, width - 1, height - 1});
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + width - 1 - d, y, d, d, 270, 90);
    p.AddArc(x + width - 1 - d, y + height - 1 - d, d, d, 0, 90);
    p.AddArc(x, y + height - 1 - d, d, d, 90, 90);
    p.CloseFigure();
    Color a, b;
    a.SetFromCOLORREF(fill);
    b.SetFromCOLORREF(border);
    SolidBrush brush(a);
    Pen pen(b);
    g.FillPath(&brush, &p);
    g.DrawPath(&pen, &p);
}
void label(HDC dc, RECT r, const wstring &text, COLORREF c, HFONT f, UINT align = DT_LEFT)
{
    auto prev = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    DrawTextW(dc, text.c_str(), -1, &r, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, prev);
}
void marker(HDC dc, int x, int y, int a, COLORREF c)
{
    box(dc, x - a - 1, y - a - 1, 2 * a + 3, 2 * a + 3, a + 1, ink, RGB(15, 18, 25));
    box(dc, x - a + 2, y - a + 2, 2 * a - 3, 2 * a - 3, a, c, c);
}
void drawPicker(HWND control, HDC dc)
{
    RECT r;
    GetClientRect(control, &r);
    int w = r.right, h = r.bottom, id = GetDlgCtrlID(control);
    int a = MulDiv(8, GetDpiForWindow(control), 96);
    HFONT font = (HFONT)SendMessageW(GetParent(control), WM_GETFONT, 0, 0);
    FillRect(dc, &r, background);
    if (id == 60)
    {
        int radius = (min)(w, h) / 2 - a - 3;
        // The wheel is independent of brightness. Cache its pixels across drag events.
        static vector<DWORD> pixels;
        static int cw = 0, ch = 0;
        if (cw != w || ch != h)
        {
            cw = w;
            ch = h;
            pixels.resize(w * h);
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                {
                    double dx = x - w / 2, dy = y - h / 2, l = hypot(dx, dy);
                    COLORREF c = bg;
                    if (l <= radius + 1 && l >= radius * .79 - 1)
                    {
                        c = hsv(fmod(atan2(dy, dx) / rad + 360, 360.), 1, 1);
                        double mix = unit((max)(l - radius, radius * .79 - l));
                        auto blend = [&](int u, int v) { return int(u + (v - u) * mix); };
                        c = RGB(blend(GetRValue(c), (bg & 255)), blend(GetGValue(c), ((bg >> 8) & 255)),
                                blend(GetBValue(c), (bg >> 16)));
                    }
                    pixels[y * w + x] = RGB(GetBValue(c), GetGValue(c), GetRValue(c));
                }
        }
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
        SetDIBitsToDevice(dc, 0, 0, w, h, 0, 0, 0, h, pixels.data(), &bi, DIB_RGB_COLORS);
        int orbit = lround(radius * .895), sample = lround(radius * .665);
        COLORREF c = hsv(hue, sat, val);
        box(dc, w / 2 - sample, h / 2 - sample, 2 * sample + 1, 2 * sample + 1, sample, c, c);
        bool light = GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114 > 145000;
        label(dc, r, to_wstring(lround(hue) % 360) + L"\u00B0", light ? bg : ink, heading, DT_CENTER);
        marker(dc, w / 2 + lround(orbit * cos(hue * rad)), h / 2 + lround(orbit * sin(hue * rad)), a + 2,
               hsv(hue, 1, 1));
    }
    else if (id == 63)
    {
        auto c = hsv(hue, sat, val);
        label(dc, r, to_wstring(GetRValue(c)) + L"  " + to_wstring(GetGValue(c)) + L"  " + to_wstring(GetBValue(c)),
              ink, bold);
    }
    else
    {
        double amount = id == 61 ? sat : val;
        RECT title{0, 0, w, h / 2};
        label(dc, title, id == 61 ? L"Saturation" : L"Brightness", ink, bold);
        label(dc, title, to_wstring(lround(100 * amount)) + L"%", ink, font, DT_RIGHT);
        int pad = a + 2, y = h - pad - 1;
        {
            using namespace Gdiplus;
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            Color start, end;
            start.SetFromCOLORREF(id == 61 ? hsv(hue, 0, 1) : 0);
            end.SetFromCOLORREF(hsv(hue, id == 61 ? 1 : sat, 1));
            LinearGradientBrush gradient(Point(pad, y), Point(w - pad, y), start, end);
            gradient.SetWrapMode(WrapModeTileFlipX);
            Pen track(&gradient, REAL(a) * .85f);
            track.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
            g.DrawLine(&track, pad, y, w - pad, y);
        }
        marker(dc, pad + int(round(amount * (w - 2 * pad))), y, a - 1,
               id == 61 ? hsv(hue, sat, 1) : hsv(hue, sat, val));
    }
    if (GetFocus() == control && !(SendMessageW(control, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
        DrawFocusRect(dc, &r);
}
LRESULT CALLBACK picker(HWND c, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR)
{
    HWND w = GetParent(c);
    int id = GetDlgCtrlID(c);
    RECT r;
    GetClientRect(c, &r);
    if (m == WM_PAINT || m == WM_PRINTCLIENT)
    {
        PAINTSTRUCT ps{};
        HDC dc = m == WM_PAINT ? BeginPaint(c, &ps) : (HDC)wp;
        HDC tmp = CreateCompatibleDC(dc);
        auto bmp = CreateCompatibleBitmap(dc, r.right, r.bottom);
        auto prev = SelectObject(tmp, bmp);
        drawPicker(c, tmp);
        BitBlt(dc, 0, 0, r.right, r.bottom, tmp, 0, 0, SRCCOPY);
        SelectObject(tmp, prev);
        DeleteObject(bmp);
        DeleteDC(tmp);
        if (m == WM_PAINT)
            EndPaint(c, &ps);
        return 0;
    }
    if (m == WM_ERASEBKGND)
        return 1;
    if (id == 63)
        return DefSubclassProc(c, m, wp, lp);
    if (m == WM_GETDLGCODE)
        return DLGC_WANTARROWS;
    if (m == WM_SETFOCUS || m == WM_KILLFOCUS)
        InvalidateRect(c, nullptr, FALSE);
    if (m == WM_KEYDOWN && (wp >= VK_LEFT && wp <= VK_DOWN))
    {
        double delta = (wp == VK_LEFT || wp == VK_DOWN) ? -1 : 1;
        if (id == 60)
        {
            hue = fmod(hue + delta + 360, 360.);
            if (!sat)
                sat = 1;
            if (!val)
                val = 1;
        }
        else if (id == 61)
            sat = unit(sat + delta / 100);
        else
            val = unit(val + delta / 100);
        refresh(w);
        return 0;
    }
    if (m == WM_LBUTTONUP && GetCapture() == c)
    {
        ReleaseCapture();
        return 0;
    }
    if (m == WM_LBUTTONDOWN || (m == WM_MOUSEMOVE && GetCapture() == c))
    {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp), a = MulDiv(8, GetDpiForWindow(c), 96);
        if (id == 60)
        {
            double dx = x - r.right / 2, dy = y - r.bottom / 2, l = hypot(dx, dy),
                   radius = (min)(r.right, r.bottom) / 2 - a - 3;
            if (m == WM_LBUTTONDOWN && (l > radius + 3 || l < radius * .79 - 3))
                return 0;
            if (l > 0)
                hue = fmod(atan2(dy, dx) / rad + 360, 360.);
            if (!sat)
                sat = 1;
            if (!val)
                val = 1;
        }
        else
        {
            double t = unit(double(x - a - 2) / (r.right - 2 * a - 4));
            if (id == 61)
                sat = t;
            else
                val = t;
        }
        if (m == WM_LBUTTONDOWN)
        {
            SetFocus(c);
            SetCapture(c);
        }
        refresh(w);
        return 0;
    }
    return DefSubclassProc(c, m, wp, lp);
}
#include "darkmenu.h"

LRESULT CALLBACK hexMenu(HWND c, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR)
{
    if (m != WM_CONTEXTMENU)
        return DefSubclassProc(c, m, wp, lp);
    RECT anchor{};
    if (lp == -1)
        GetWindowRect(c, &anchor);
    else
        anchor = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp), GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    vector<wstring> choices;
    vector<UINT> commands;
    auto add = [&](const wchar_t *name, UINT command) {
        choices.emplace_back(name);
        commands.push_back(command);
    };
    if (SendMessageW(c, EM_CANUNDO, 0, 0))
        add(L"Undo", WM_UNDO);
    DWORD start{}, end{};
    SendMessageW(c, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
    if (start != end)
    {
        add(L"Cut", WM_CUT);
        add(L"Copy", WM_COPY);
        add(L"Delete", WM_CLEAR);
    }
    if (IsClipboardFormatAvailable(CF_UNICODETEXT))
        add(L"Paste", WM_PASTE);
    add(L"Select all", EM_SETSEL);
    int pick = darkMenu(GetParent(c), anchor, choices, -1, 30);
    if (pick >= 0 && IsWindow(c))
        SendMessageW(c, commands[pick], 0, commands[pick] == EM_SETSEL ? -1 : 0);
    return 0;
}
LRESULT CALLBACK buttonHover(HWND c, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR)
{
    if (m == WM_MOUSEMOVE && !GetPropW(c, L"LCR.hot"))
    {
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, c, 0};
        if (TrackMouseEvent(&track))
            SetPropW(c, L"LCR.hot", (HANDLE)1);
        InvalidateRect(c, nullptr, FALSE);
    }
    if (m == WM_MOUSELEAVE || m == WM_NCDESTROY)
    {
        RemovePropW(c, L"LCR.hot");
        if (m == WM_MOUSELEAVE)
            InvalidateRect(c, nullptr, FALSE);
    }
    return DefSubclassProc(c, m, wp, lp);
}
void initUi(HWND w)
{
    // At large system DPI the dialog units can put Apply below the taskbar.
    // Compress vertical spacing only, leaving text and horizontal room intact.
    RECT frame{}, client{};
    MONITORINFO monitor{sizeof monitor};
    GetWindowRect(w, &frame);
    GetClientRect(w, &client);
    GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &monitor);
    auto work = monitor.rcWork;
    int available = work.bottom - work.top - 8;
    int height = frame.bottom - frame.top;
    if (GetDlgItem(w, 76) && available > 0 && available < height)
    {
        int target = (max)(int(client.bottom * .75), int(client.bottom + available - height));
        for (HWND c = GetWindow(w, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT))
        {
            RECT r;
            GetWindowRect(c, &r);
            MapWindowPoints(nullptr, w, (POINT *)&r, 2);
            int top = MulDiv(r.top, target, client.bottom);
            int h = MulDiv(r.bottom, target, client.bottom) - top;
            int id = GetDlgCtrlID(c);
            if (id == 30 || id == 63 || id == 50 || id == 11 || id == 14)
                h = r.bottom - r.top;
            SetWindowPos(c, nullptr, r.left, top, r.right - r.left, h, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        SetWindowPos(w, nullptr, frame.left, work.top + 4, frame.right - frame.left,
                     height - client.bottom + target, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (auto edit = GetDlgItem(w, 30))
    {
        SetWindowSubclass(edit, hexMenu, 1, 0);
        SendDlgItemMessageW(w, 13, WM_SETFONT, (WPARAM)heading, FALSE);
    }
    for (HWND c = GetWindow(w, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT))
    {
        wchar_t name[32]{};
        GetClassNameW(c, name, 32);
        if (!lstrcmpiW(name, L"BUTTON"))
            SetWindowSubclass(c, buttonHover, 1, 0);
    }
}
void drawButton(HWND w, DRAWITEMSTRUCT &d)
{
    auto dc = d.hDC;
    auto r = d.rcItem;
    int id = d.CtlID, width = r.right, h = r.bottom, a = MulDiv(8, GetDpiForWindow(w), 96);
    wchar_t t[64];
    GetWindowTextW(d.hwndItem, t, 64);
    FillRect(dc, &r, background);
    bool down = d.itemState & ODS_SELECTED;
    bool hot = GetPropW(d.hwndItem, L"LCR.hot") != nullptr;
    auto line = hot ? RGB(88, 102, 125) : outline;
    auto font = (HFONT)SendMessageW(w, WM_GETFONT, 0, 0);
    if (id >= 20 && id <= 25)
    {
        int s = (min)(width, h) - a;
        int x = (width - s) / 2, y = (h - s) / 2;
        auto c = palette[id - 20];
        if (hot || c == hsv(hue, sat, val))
            box(dc, x - 3, y - 3, s + 6, s + 6, s, bg, ink);
        box(dc, x, y, s, s, s, c, id == 25 ? muted : c);
        if (id == 25)
        {
            auto pen = CreatePen(PS_SOLID, 2, muted);
            auto old = SelectObject(dc, pen);
            MoveToEx(dc, x + s / 4, y + 3 * s / 4, nullptr);
            LineTo(dc, x + 3 * s / 4, y + s / 4);
            SelectObject(dc, old);
            DeleteObject(pen);
        }
    }
    else if (id == 53)
    {
        int y = h / 2 - a;
        box(dc, 0, y, 4 * a, 2 * a, a, startupOn ? accent : line, startupOn ? accent : line);
        box(dc, (startupOn ? 2 * a : 0) + 2, y + 2, 2 * a - 4, 2 * a - 4, a, startupOn ? bg : ink,
            startupOn ? bg : ink);
        RECT text{5 * a, 0, width, h};
        label(dc, text, t, ink, (HFONT)SendMessageW(w, WM_GETFONT, 0, 0));
    }
    else if (id >= 40 && id <= 42)
    {
        bool on = selected[id - 40];
        const wchar_t *sub[] = {L"RTX 4070 Ti SUPER", L"Z790 UD AX", L"Corsair Dominator"};
        box(dc, 0, 0, width, h, a, on ? (hot ? RGB(34, 63, 66) : RGB(23, 45, 48)) : (hot ? hoverFill : panel),
            on ? (hot ? accent : RGB(51, 113, 105)) : line);
        RECT top{a * 3 / 2, h / 9, width - a, h / 2 + 3}, bottom{a * 3 / 2, h / 2, width - a, h - h / 10};
        label(dc, top, t, ink, bold);
        auto &light = scene.device[id - 40];
        auto rgb = light.primary;
        bool custom = id == 42 && light.mode == customRamMode;
        if (custom)
        {
            int step = (width - 3 * a) / 12;
            for (int row = 0; row < 2; ++row)
                for (int j = 0; j < 12; ++j)
                {
                    DWORD c = scene.ram[row][j];
                    box(dc, bottom.left + j * step, bottom.top + 2 + row * a, step - 1, a - 1,
                        2, RGB(c >> 16, c >> 8, c), line);
                }
        }
        else if (effects[id - 40][light.mode].colors)
        {
            box(dc, bottom.left, h * 7 / 10 - a / 2, a + 2, a + 2, a, RGB(rgb >> 16, (rgb >> 8) & 255, rgb & 255),
                muted);
            bottom.left += 2 * a;
        }
        if (!custom)
            label(dc, bottom, sub[id - 40], muted, (HFONT)SendMessageW(w, WM_GETFONT, 0, 0));
        int x = width - 11 * a / 2, y = h / 3 - a;
        box(dc, x, y, 4 * a, 2 * a, a, on ? accent : line, on ? accent : line);
        box(dc, x + (on ? 2 * a : 0) + 2, y + 2, 2 * a - 4, 2 * a - 4, a, on ? bg : ink, on ? bg : ink);
    }
    else
    {
        bool menu = (id >= 70 && id <= 73) || id == 75;
        bool utility = id == 32 || id == 51;
        auto f = (d.itemState & ODS_DISABLED) ? outline : down ? line : id == IDOK ? (hot ? RGB(147, 247, 225) : accent)
                                            : hot ? hoverFill : utility ? bg : panel;
        box(dc, 0, 0, width, h, a, f, id == IDOK ? f : utility && !hot ? bg : line);
        if (menu)
        {
            r.left += 2 * a;
            r.right -= 4 * a;
            using namespace Gdiplus;
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            Color c;
            c.SetFromCOLORREF(hot ? ink : muted);
            Pen pen(c, a * .21f);
            int x = width - 2 * a, y = h / 2;
            Point points[] = {{x-a/2, y-a/4}, {x, y+a/4}, {x+a/2, y-a/4}};
            g.DrawLines(&pen, points, 3);
        }
        if (id == 74 && scene.device[2].mode != customRamMode)
        {
            auto rgb = scene.device[2].secondary;
            box(dc, 2*a, h/2-a, 2*a, 2*a, a, RGB(rgb >> 16, rgb >> 8, rgb), muted);
            r.left += 3 * a;
        }
        if (id == 76)
        {
            using namespace Gdiplus;
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            Color c;
            c.SetFromCOLORREF(accent);
            Pen pen(c, a * .18f);
            int x = 3*a, y = h/2, k = a*7/8;
            Point cube[] = {{x,y-a},{x+k,y-a/2},{x+k,y+a/2},{x,y+a},{x-k,y+a/2},{x-k,y-a/2}};
            g.DrawPolygon(&pen, cube, 6);
            g.DrawLine(&pen, cube[1], Point(x,y));
            g.DrawLine(&pen, cube[5], Point(x,y));
            g.DrawLine(&pen, cube[3], Point(x,y));
            r.left += 3*a;
        }
        label(dc, r, t, (d.itemState & ODS_DISABLED) ? muted : id == IDOK && !down ? bg : utility && !hot ? muted : ink,
              utility || (menu && id != 75) ? font : bold, menu ? DT_LEFT : DT_CENTER);
    }
    if ((d.itemState & ODS_FOCUS) && !(d.itemState & ODS_NOFOCUSRECT) &&
        !(SendMessageW(w, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
    {
        InflateRect(&r, -3, -3);
        DrawFocusRect(dc, &r);
    }
}
