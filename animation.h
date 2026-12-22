#pragma once
#include <cmath>

// The preview and SDK writer sample the same clock-based functions. Dropped
// frames cannot change the pace. Pixels are 0xRRGGBB, not Windows COLORREF.
namespace motion
{
double clamp01(double x) { return clamp(x, 0., 1.); }
double frac(double x) { return x - floor(x); }
DWORD blend(DWORD a, DWORD b, double weight)
{
    weight = clamp01(weight);
    DWORD result = 0;
    for (int shift : {0, 8, 16})
    {
        double x = (a >> shift) & 255, y = (b >> shift) & 255;
        result |= DWORD(x + (y - x) * weight + .5) << shift;
    }
    return result;
}
double wave(double phase) { return .5 - .5 * cos(6.283185307179586 * phase); }
DWORD spectrum(double phase)
{
    constexpr DWORD stops[] = {0xff2645, 0xffab16, 0x42fa68, 0x05e5ff, 0x6350ff, 0xed37ce, 0xff2645};
    double f = frac(phase) * 6.;
    int i = (min)(int(f), 5);
    return blend(stops[i], stops[i+1], f-i);
}
}
DWORD animationColor(const Lighting &light, int stick, int led, double seconds)
{
    using namespace motion;
    double t = seconds * (.32 + .0136 * light.speed);
    DWORD a = light.primary, b = light.secondary;
    if (light.mode == waterMode)
    {
        // Two overlapping swells with a narrow bright crest moving across the pair.
        double x = led / 11., offset = .13 * stick;
        double swell = wave(.39*t - .93*x - offset);
        double ripple = wave(.63*t + 1.7*x + offset);
        double crest = pow(wave(.39*t - .93*x - offset + .065), 12.);
        DWORD color = blend(a, b, .8*swell + .2*ripple);
        return blend(0, color, .18 + .42*swell + .18*ripple + .22*crest);
    }
    if (light.mode == stackMode)
    {
        // Each falling segment lands on the previous one. Reverse the palette
        // on the next round and drain the stack before the next drop.
        double step = (t + .21*stick) * 2.35;
        if (frac(step / 28.) >= .5)
            swap(a, b);
        double phase = fmod(step, 14.);
        double height = 11 - led;
        DWORD layer = blend(a, b, height / 11.);
        if (phase >= 12.)
            return blend(0, layer, clamp01(12. - height - (phase - 12.5)*8.));
        double base = floor(phase), u = (min)(1., frac(phase) * 1.14);
        if (height < base)
            return layer;
        double head = 11. - (11. - base)*u*u;
        return blend(0, layer, 1. - abs(height - head));
    }
    return a;
}

bool previewAnimated()
{
    for (int g = 0; g < 3; ++g)
        if (scene.device[g].mode && !(g == 2 && scene.device[g].mode == customRamMode))
            return true;
    return false;
}

DWORD previewColor(int group, int stick, int led, double seconds)
{
    using namespace motion;
    if (group < 0 || group > 2)
        return 0;
    const auto &l = scene.device[group];
    int n = clamp(led, 0, 11), d = clamp(stick, 0, 1);
    if (!l.mode)
        return l.primary;
    double t = seconds * (.12 + .005*l.speed), x = n / 12.;
    if (group != 2)
    {
        switch (l.mode)
        {
        case 1: return blend(0, l.primary, .08 + .92*wave(t));
        case 2: return frac(t) < .35 ? l.primary : 0;
        case 3: return frac(t) < .14 || (frac(t) > .24 && frac(t) < .38) ? l.primary : 0;
        default: return spectrum(t*.45 + (l.mode == 5 ? x : 0.));
        }
    }
    if (streamed(l.mode))
        return animationColor(l, d, n, seconds);
    if (l.mode == customRamMode)
        return scene.ram[d][n];
    t += d*.06;
    DWORD mix = blend(l.primary, l.secondary, wave(t-x));
    switch (l.mode)
    {
    case 1: return blend(l.primary, l.secondary, wave(t));
    case 2: return blend(0, frac(t*.5) < .5 ? l.primary : l.secondary, wave(t));
    case 3: return spectrum(t-x);
    case 4: return mix;
    case 5: return blend(0, mix, 1.-abs(wave(t)-x)*4.);
    case 6: return blend(0, mix, pow(frac(x-t*1.4), 4.));
    case 7: return frac(3*x-t) < .5 ? l.primary : 0;
    case 8: return spectrum(t);
    case 9: return frac(t) >= x ? l.primary : 0;
    }
    return l.primary;
}
