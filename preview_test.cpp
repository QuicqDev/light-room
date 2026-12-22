// Compare incremental lighting with a full pass without opening a window.
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
using namespace std;
#include "effects.h"
#include "animation.h"
#include "case3d.h"

int main()
{
    caseview::Renderer view;
    view.geometry(520, 560);
    if (view.rotors.size() != 10 ||
        count_if(view.rotors.begin(), view.rotors.end(), [](const auto &r) { return r.controlled; }) != 7)
        return 3;
    view.light(0, 0);
    const auto initial = view.pixels;
    view.light(0, .3);
    if (view.pixels == initial)
        return 4;
    const auto paused = view.pixels;
    view.light(0, .3);
    if (view.pixels != paused)
        return 5;
    int visible[27]{};
    for (auto sample : view.surface)
        if (sample.id > 0 && sample.id <= 26)
            ++visible[sample.id];
    for (int i = 1; i <= 26; ++i)
        if (!visible[i])
        {
            printf("Lighting source %d is occluded\n", i);
            return 1;
        }
    for (DWORD mode : {waterMode, stackMode, customRamMode, 0ul})
    {
        scene.device[2].mode = mode;
        for (int frame = 0; frame < 8; ++frame)
        {
            if (!mode)
                scene.device[frame % 2].primary = 0x101010 * frame;
            scene.ram[frame % 2][frame] = 0xff6543;
            double t = frame * .42;
            view.light(t);
            const auto copy = view.pixels;
            view.firstFrame = true;
            view.light(t);
            if (view.pixels != copy)
            {
                printf("Mismatch at mode %lu frame %d\n", mode, frame);
                return 2;
            }
        }
    }
    puts("All 26 sources visible and 32 frames match a full render.");
}
