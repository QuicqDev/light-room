#pragma once
struct Effect
{
    const wchar_t *name;
    int colors;
};
const vector<Effect> effects[] = {
    {{L"Direct", 1},
     {L"Breathing", 1},
     {L"Flashing", 1},
     {L"Dual Flashing", 1},
     {L"Color Cycle", 0},
     {L"Spectrum Cycle", 0}},
    {{L"Static", 1}, {L"Breathing", 1}, {L"Flashing", 1}, {L"Double Flash", 1}, {L"Color Cycle", 0}, {L"Random", 0}},
    {{L"Direct", 1},
     {L"Color Shift", 2},
     {L"Color Pulse", 2},
     {L"Rainbow Wave", 0},
     {L"Color Wave", 2},
     {L"Visor", 2},
     {L"Rain", 2},
     {L"Marquee", 1},
     {L"Rainbow", 0},
     {L"Sequential", 1}}};
struct Lighting
{
    DWORD mode = 0, speed = 50, primary = 0x00C1FF, secondary = 0xB189FF;
    bool valid(int g) const
    {
        return mode < effects[g].size() && speed <= 100 && primary <= 0xffffff && secondary <= 0xffffff;
    }
};
struct Scene
{
    DWORD mask = 0;
    Lighting device[3];
    bool valid() const
    {
        return mask <= 7 && device[0].valid(0) && device[1].valid(1) && device[2].valid(2);
    }
};
Scene scene;
wstring hexOf(DWORD rgb)
{
    wchar_t hex[9];
    swprintf_s(hex, L"%06X", rgb);
    return hex;
}
wstring args(int group, const wstring &hex)
{
    if (hex.empty())
        return L"--list-detailed";
    if (hex.size() != 6 || hex.find_first_not_of(L"0123456789abcdefABCDEF") != wstring::npos || !scene.valid())
        throw runtime_error("Invalid lighting settings.");
    const wchar_t *targets[] = {LR"(-d "Gigabyte GeForce RTX 4070 Ti SUPER AERO OC")",
                                LR"(-d "Z790 UD AX" -z 0 -sz 1 -d "Z790 UD AX" -z 1 -sz 1 -d "Z790 UD AX")",
                                L"-d 0"};
    auto &s = scene.device[group];
    auto effect = effects[group][s.mode];
    wstring out = wstring(L" -m \"") + effect.name + L"\"";
    if (effect.colors)
        out += L" -c " + hex;
    if (effect.colors == 2)
        out += L"," + hexOf(s.secondary);
    if (s.mode)
        out += L" -s " + to_wstring(s.speed);
    // The isolated Corsair scan must find exactly two DIMMs before a write.
    wstring command = targets[group] + out;
    if (group == 2)
        command += L" -d 1" + out;
    return command;
}
