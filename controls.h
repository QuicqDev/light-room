#pragma once
#include "ram.h"
DWORD selection()
{
    return DWORD(selected[0]) | (DWORD(selected[1]) << 1) | (DWORD(selected[2]) << 2);
}
int firstGroup()
{
    return selected[0] ? 0 : selected[1] ? 1 : selected[2] ? 2 : 0;
}
void showScene(HWND w)
{
    auto &first = scene.device[firstGroup()];
    loading = true;
    SetDlgItemTextW(w, 30, hexOf(first.primary).c_str());
    loading = false;
    for (int g = 0; g < 3; g++)
    {
        auto &light = scene.device[g];
        wstring title = light.mode ? effects[g][light.mode].name : L"Static";
        if (g == 2 && light.mode == customRamMode)
            title = L"Custom LEDs";
        SetDlgItemTextW(w, 70 + g, (title + L"  \u2304").c_str());
        InvalidateRect(GetDlgItem(w, 40 + g), nullptr, FALSE);
    }
    SetDlgItemTextW(w, 73, (L"Speed  " + to_wstring(first.speed) + L"%  \u2304").c_str());
    SetDlgItemTextW(w, 74, scene.device[2].mode == customRamMode ? L"Edit 24 LEDs..." : L"Set second color");
    InvalidateRect(GetDlgItem(w, 74), nullptr, FALSE);
}
int choose(HWND w, int id, vector<wstring> choices, int checked = -1)
{
    HMENU menu = CreatePopupMenu();
    int index = 0;
    for (const auto &text : choices)
    {
        AppendMenuW(menu, MF_STRING | (index == checked ? MF_CHECKED : 0), index + 1, text.c_str());
        index++;
    }
    RECT r;
    GetWindowRect(GetDlgItem(w, id), &r);
    int result = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, r.left, r.bottom, 0, w, nullptr);
    DestroyMenu(menu);
    return result - 1;
}
void effectMenu(HWND w, int id)
{
    if (id <= 72)
    {
        int g = id - 70;
        auto &light = scene.device[g];
        vector<wstring> choices;
        for (auto m : effects[g])
            choices.emplace_back(choices.empty() ? L"Static" : m.name);
        if (g == 2)
        {
            choices[customRamMode] = L"Custom LEDs... (static)";
            choices.emplace_back(L"Ocean   /   Color Wave");
            choices.emplace_back(L"Embers   /   Color Pulse");
        }
        int pick = choose(w, id, choices, light.mode);
        if (pick < 0)
            return;
        if (g == 2 && pick == customRamMode)
        {
            if (editRam(w))
                showScene(w);
            return;
        }
        if (g == 2 && pick > int(customRamMode))
        {
            light = pick == 11 ? Lighting{4, 25, 0x0040ff, 0x00ffcd} : Lighting{2, 25, 0xff3600, 0xffae22};
            pick = int(light.mode);
        }
        light.mode = pick;
        selected[g] = true;
        int colors = effects[g][pick].colors;
        SetDlgItemTextW(w, 50,
                        colors == 0   ? L"This effect uses its own colors."
                        : colors == 2 ? L"Set color 2, then pick the main color with the ring."
                                      : L"Use the ring to color all selected devices.");
    }
    else if (id == 73)
    {
        int pick = choose(w, id, {L"Very slow  10%", L"Slow  25%", L"Medium  50%", L"Fast  75%", L"Very fast  100%"});
        if (pick < 0)
            return;
        int values[] = {10, 25, 50, 75, 100};
        for (int g = 0; g < 3; g++)
            if (selected[g])
                scene.device[g].speed = values[pick];
        SetDlgItemTextW(w, 50, L"Speed applies to selected effects that support it.");
    }
    else if (id == 74)
    {
        if (scene.device[2].mode == customRamMode)
        {
            if (editRam(w))
                showScene(w);
            return;
        }
        scene.device[2].secondary = scene.device[firstGroup()].primary;
        SetDlgItemTextW(w, 50, L"RAM color 2 saved in the preview. Now choose the main color.");
    }
    else
    {
        int pick = choose(w, id,
                          {L"Glacier   /   ice blue", L"Sunset   /   amber and rose", L"Aurora   /   teal and violet",
                           L"Rainbow   /   automatic", L"Lights off", L"Restore only selected devices..."});
        if (pick < 0)
            return;
        if (pick == 5)
        {
            auto saved = loadScene();
            if (!(saved.mask & selection()))
            {
                SetDlgItemTextW(w, 50, L"Apply a color to the selected devices first.");
                return;
            }
            if (MessageBoxW(
                    w, L"Remove unselected devices from automatic restore? Their current lights will stay unchanged.",
                    L"Restore only selected devices", MB_OKCANCEL | MB_ICONQUESTION) == IDOK)
            {
                saved.mask &= selection();
                saveScene(saved);
                SetDlgItemTextW(w, 50, L"Updated the devices restored at sign-in and wake.");
            }
            return;
        }
        if (!selection())
        {
            SetDlgItemTextW(w, 50, L"Select a device before choosing a scene.");
            return;
        }
        const DWORD colors[][3] = {{0x00C1FF, 0x00C1FF, 0x00C1FF},
                                   {0xff7c36, 0xff355d, 0xffae52},
                                   {0x26dfc2, 0x9060ff, 0x27eccf},
                                   {0xffffff, 0xffffff, 0xffffff},
                                   {0, 0, 0}};
        const DWORD modes[][3] = {{0, 0, 0}, {0, 1, 1}, {1, 0, 4}, {4, 4, 3}, {0, 0, 0}};
        for (int g = 0; g < 3; g++)
            if (selected[g])
                scene.device[g] = {modes[pick][g], 50, colors[pick][g], pick == 1 ? 0xff246au : 0xa054ffu};
        SetDlgItemTextW(w, 50, L"Scene preview ready. Apply sends it to selected devices.");
    }
    showScene(w);
}
