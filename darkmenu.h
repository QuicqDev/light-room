#pragma once

// The menu owns no persistent HWND or GDI objects. Its state lives until the
// popup loses activation, the user picks a row or the owner is destroyed.
namespace uiMenu
{
struct List
{
    const vector<wstring> &items;
    HFONT font;
    int checked, id, row, pad, hot, result = -1, first = 0, visible = 0;
    bool done = false;

    int count() const { return int(items.size()); }
    void highlight(HWND w, int next)
    {
        if (next == hot)
            return;
        hot = next;
        if (hot >= 0)
            first = clamp(first, hot - visible + 1, hot);
        InvalidateRect(w, nullptr, FALSE);
    }
    void paint(HDC dc, RECT r)
    {
        FillRect(dc, &r, background);
        box(dc, 0, 0, r.right, r.bottom, pad * 2, panel, outline);
        const COLORREF chips[][3] = {
            {RGB(0,193,255), RGB(0,193,255), RGB(0,193,255)},
            {RGB(255,124,54), RGB(255,53,93), RGB(255,174,82)},
            {RGB(38,223,194), RGB(144,96,255), RGB(39,236,207)},
            {RGB(255,86,110), RGB(90,240,178), RGB(130,134,255)}, {0,0,0}};
        for (int i = first; i < first + visible; ++i)
        {
            int y = pad + (i - first) * row;
            if (i == hot)
                box(dc, pad, y, r.right - 2 * pad, row, pad, hoverFill, hoverFill);
            RECT text{3 * pad, y, r.right - 3 * pad, y + row};
            if (checked == i)
                box(dc, pad + 1, y + row / 4, (max)(3, pad / 2), row / 2, pad, accent, accent);
            label(dc, text, items[i], i == checked ? accent : ink, i == checked ? bold : font);
            if (id == 75 && i < 5)
                for (int j = 0; j < 3; ++j)
                    box(dc, text.right - (3-j)*3*pad, y + row/2-pad, pad*2, pad*2, pad,
                        chips[i][j], i == 4 ? muted : chips[i][j]);
        }
        if (visible < count())
            box(dc, r.right - pad, pad + first * row * visible / count(), pad / 2,
                row * visible * visible / count(), pad, muted, muted);
    }
};
LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_NCCREATE)
        SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lp)->lpCreateParams);
    auto s = (List *)GetWindowLongPtrW(w, GWLP_USERDATA);
    if (!s)
        return DefWindowProcW(w, m, wp, lp);
    switch (m)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(w, &ps);
        RECT r;
        GetClientRect(w, &r);
        s->paint(dc, r);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE)
            break;
        [[fallthrough]];
    case WM_CANCELMODE:
    case WM_DESTROY:
    case WM_CLOSE:
        s->done = true;
        PostMessageW(w, WM_NULL, 0, 0);
        return 0;
    case WM_MOUSELEAVE:
        s->highlight(w, -1);
        return 0;
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    {
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, w, 0};
        TrackMouseEvent(&track);
        int y = GET_Y_LPARAM(lp) - s->pad;
        int next = y < 0 || y >= s->visible * s->row ? -1 : s->first + y / s->row;
        s->highlight(w, next);
        if (m != WM_MOUSEMOVE)
        {
            s->result = next;
            s->done = true;
        }
        return 0;
    }
    case WM_MOUSEWHEEL:
    case WM_KEYDOWN:
    {
        int n = s->count(), i = s->hot;
        if (m == WM_MOUSEWHEEL)
            i = clamp(i + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1), 0, n - 1);
        else switch (wp)
        {
        case VK_ESCAPE: case VK_TAB: s->done = true; return 0;
        case VK_SPACE: case VK_RETURN: s->result = i; s->done = true; return 0;
        case VK_HOME: i = 0; break;
        case VK_END: i = n - 1; break;
        case VK_DOWN: i = (i + 1) % n; break;
        case VK_UP: i = i <= 0 ? n - 1 : i - 1; break;
        default:
            for (int j = 1; j <= n; ++j)
            {
                int k = (i + j) % n;
                if (towupper(s->items[k][0]) == wp)
                {
                    i = k;
                    break;
                }
            }
        }
        s->highlight(w, i);
        return 0;
    }
    }
    return DefWindowProcW(w, m, wp, lp);
}
}
int darkMenu(HWND owner, RECT anchor, const vector<wstring> &items, int checked, int id)
{
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"LCR.DarkMenu";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpfnWndProc = uiMenu::proc;
    wc.style = CS_DROPSHADOW;
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return -1;
    int dpi = GetDpiForWindow(owner);
    auto scale = [dpi](int v) { return MulDiv(v, dpi, 96); };
    uiMenu::List s{items, (HFONT)SendMessageW(owner, WM_GETFONT, 0, 0), checked, id,
                   scale(33), scale(6), checked >= 0 ? checked : 0};
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &mi);
    RECT work = mi.rcWork;
    int width = (max)(int(anchor.right-anchor.left), scale(id == 75 ? 265 : id == 0 ? 210 : 185));
    s.visible = (min)(s.count(), int(work.bottom-work.top-2*s.pad)/s.row);
    if (s.visible <= 0)
        return -1;
    s.first = (max)(0, s.hot - s.visible + 1);
    int height = s.visible*s.row + 2*s.pad;
    int x = id == 75 ? anchor.right - width : anchor.left;
    int y = anchor.bottom + s.pad;
    if (y + height > work.bottom)
        y = anchor.top - s.pad - height;
    HWND popup = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, wc.lpszClassName, L"Options", WS_POPUP,
        clamp(x, int(work.left), (max)(int(work.left), int(work.right)-width)),
        clamp(y, int(work.top), int(work.bottom)-height), width, height, owner, nullptr, wc.hInstance, &s);
    if (!popup)
        return -1;
    auto region = CreateRoundRectRgn(0, 0, width + 1, height + 1, 4 * s.pad, 4 * s.pad);
    if (region && !SetWindowRgn(popup, region, FALSE))
        DeleteObject(region);
    ShowWindow(popup, SW_SHOW);
    SetFocus(popup);
    MSG msg{};
    while (!s.done)
    {
        int got = GetMessageW(&msg, nullptr, 0, 0);
        if (got <= 0)
        {
            if (!got)
                PostQuitMessage(int(msg.wParam));
            break;
        }
        if (msg.hwnd != popup && (msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN ||
                                  msg.message == WM_NCLBUTTONDOWN))
            break;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (IsWindow(popup))
        DestroyWindow(popup);
    return s.result;
}
int darkTrayMenu(HWND owner, POINT pt)
{
    return 1 + darkMenu(owner, {pt.x, pt.y, pt.x, pt.y}, {L"Open Light Control Room", L"Exit"}, -1, 0);
}
