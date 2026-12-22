#pragma once
#include <cmath>
#include <commctrl.h>
#include <dwmapi.h>
#include <gdiplus.h>
#include <windowsx.h>
#pragma comment(lib, "gdiplus.lib")
constexpr COLORREF bg = RGB(19, 22, 29), panel = RGB(35, 40, 51), ink = RGB(240, 244, 250), muted = RGB(165, 177, 195),
                   accent = RGB(109, 224, 210);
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
                    if (l <= radius + 1 && l >= radius * .76 - 1)
                    {
                        c = hsv(fmod(atan2(dy, dx) / rad + 360, 360.), 1, 1);
                        double mix = unit((max)(l - radius, radius * .76 - l));
                        auto blend = [&](int u, int v) { return int(u + (v - u) * mix); };
                        c = RGB(blend(GetRValue(c), 19), blend(GetGValue(c), 22), blend(GetBValue(c), 29));
                    }
                    pixels[y * w + x] = RGB(GetBValue(c), GetGValue(c), GetRValue(c));
                }
        }
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
        SetDIBitsToDevice(dc, 0, 0, w, h, 0, 0, 0, h, pixels.data(), &bi, DIB_RGB_COLORS);
        int orbit = lround(radius * .88), sample = lround(radius * .57);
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
        label(dc, title, id == 61 ? L"Saturation" : L"Brightness", ink, font);
        label(dc, title, to_wstring(lround(100 * amount)) + L"%", muted, font, DT_RIGHT);
        int pad = a + 2, y = h - pad - 1;
        for (int x = pad; x <= w - pad; x++)
        {
            double t = double(x - pad) / (w - 2 * pad);
            RECT stripe{x, y - a / 2, x + 1, y + a / 2};
            SetDCBrushColor(dc, id == 61 ? hsv(hue, t, 1) : hsv(hue, sat, t));
            FillRect(dc, &stripe, (HBRUSH)GetStockObject(DC_BRUSH));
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
            if (m == WM_LBUTTONDOWN && (l > radius + 3 || l < radius * .76 - 3))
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
void drawButton(HWND w, DRAWITEMSTRUCT &d)
{
    auto dc = d.hDC;
    auto r = d.rcItem;
    int id = d.CtlID, width = r.right, h = r.bottom, a = MulDiv(8, GetDpiForWindow(w), 96);
    wchar_t t[64];
    GetWindowTextW(d.hwndItem, t, 64);
    FillRect(dc, &r, background);
    bool down = d.itemState & ODS_SELECTED;
    auto line = RGB(60, 69, 85);
    if (id >= 20 && id <= 25)
    {
        int s = (min)(width, h) - a;
        int x = (width - s) / 2, y = (h - s) / 2;
        auto c = palette[id - 20];
        if (c == hsv(hue, sat, val))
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
        box(dc, 0, 0, width, h, a, on ? RGB(27, 49, 52) : panel, on ? RGB(57, 130, 125) : line);
        RECT top{a + 3, h / 9, width - a, h / 2 + 3}, bottom{a + 3, h / 2, width - a, h - h / 10};
        label(dc, top, t, ink, bold);
        auto &light = scene.device[id - 40];
        auto rgb = light.primary;
        bool custom = id == 42 && light.mode == customRamMode;
        if (custom)
        {
            int step = (width - 7 * a) / 12;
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
        int x = width - 5 * a, y = h / 3 - a;
        box(dc, x, y, 4 * a, 2 * a, a, on ? accent : line, on ? accent : line);
        box(dc, x + (on ? 2 * a : 0) + 2, y + 2, 2 * a - 4, 2 * a - 4, a, on ? bg : ink, on ? bg : ink);
    }
    else
    {
        auto f = id == IDOK ? accent : panel;
        box(dc, 0, 0, width, h, a, down ? line : f, id == IDOK ? accent : line);
        if (id == 74 && scene.device[2].mode != customRamMode)
        {
            auto rgb = scene.device[2].secondary;
            box(dc, a, h / 2 - a + 1, 2 * a, 2 * a, a, RGB(rgb >> 16, (rgb >> 8) & 255, rgb & 255), muted);
            r.left += 3 * a;
        }
        label(dc, r, t, id == IDOK && !down ? bg : ink, bold, DT_CENTER);
    }
    if ((d.itemState & ODS_FOCUS) && !(d.itemState & ODS_NOFOCUSRECT) &&
        !(SendMessageW(w, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
    {
        InflateRect(&r, -3, -3);
        DrawFocusRect(dc, &r);
    }
}
