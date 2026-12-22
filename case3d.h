#pragma once
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>
#include <windowsx.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")

// The mesh is rasterized only when the camera or viewport changes. Each
// sample remembers its material so light changes need no geometry passes.
namespace caseview
{
constexpr float pi = 3.14159265f;
struct V
{
    float x, y, z;
    V operator+(V b) const
    {
        return {x + b.x, y + b.y, z + b.z};
    }
    V operator-(V b) const
    {
        return {x - b.x, y - b.y, z - b.z};
    }
    V operator*(float a) const
    {
        return {x * a, y * a, z * a};
    }
    float dot(V b) const
    {
        return x * b.x + y * b.y + z * b.z;
    }
    V cross(V b) const
    {
        return {y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x};
    }
    V unit() const
    {
        return *this * (1 / sqrtf(dot(*this) + 1e-12f));
    }
};
constexpr V X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
int clampi(int a, int n)
{
    return a < 0 ? 0 : a > n ? n : a;
}
float sat(float a)
{
    return a < 0 ? 0 : a > 1 ? 1 : a;
}
V rgb(DWORD c)
{
    return {float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255)};
}
DWORD pack(V c)
{
    return DWORD(clampi(int(c.x), 255) << 16 | clampi(int(c.y), 255) << 8 | clampi(int(c.z), 255));
}
struct Mat
{
    DWORD base;
    int source;
    float gain;
    Mat(DWORD c, int s = 0, float g = 0) : base(c), source(s), gain(g)
    {
    }
};
const Mat black(0x101218), iron(0x292d36), edge(0x49505c), silver(0xc3cbd4), pcb(0x191c24);
struct Sample
{
    float depth;
    DWORD base;
    BYTE id, power, spill, glass;
};
struct Renderer
{
    int w = 0, h = 0, aa = 1, bw = 0, bh = 0;
    float yaw = .36f, pitch = .19f, zoom = .93f, scale = 1;
    V eye, right, up;
    bool neutral = false;
    // Rotor planes are depth-tested with the case. Cache only the visible
    // pixels in local polar coordinates, including the sweep of each vane.
    struct Rotor
    {
        V center, a, b;
        float radius;
        bool controlled;
    };
    struct Vane
    {
        int index;
        DWORD base;
        BYTE angle;
    };
    std::vector<Rotor> rotors;
    std::vector<Vane> vanes;
    void spin(double seconds)
    {
        // Nine blades, one revolution per ten seconds. Width and lighting
        // are periodic in blade space, so no geometry or trig per tick.
        int offset = int(fmod(seconds * .9, 1.) * 256);
        for (auto &v : vanes)
        {
            auto &pixel = pixels[v.index];
            v.base = pixel;
            int phase = (v.angle - offset) & 255;
            int shade = phase < 155 ? 235 - phase / 2 : 95;
            if (phase < 8)
                shade = 95 + phase * 17;
            if (phase >= 155 && phase < 163)
                shade = 158 - (phase - 155) * 8;
            pixel = (((pixel & 0xff00ff) * shade >> 8) & 0xff00ff) | (((pixel & 0xff00) * shade >> 8) & 0xff00);
        }
    }
    std::vector<Sample> surface;
    std::vector<V> glow, tmp, emissionGrid;
    RECT bounds[27]{};
    DWORD lastColor[27]{};
    bool firstFrame = true;
    std::vector<DWORD> pixels;
    V project(V p) const
    {
        float d = 1550 - eye.dot(p);
        return {w * .5f + scale * right.dot(p) / d, h * .5f - scale * up.dot(p) / d, 1 / d};
    }
    void tri(V a, V b, V c, Sample m)
    {
        V u = b - a, v = c - a;
        float det = u.x * v.y - v.x * u.y;
        if (fabsf(det) < .00001f)
            return;
        int l = clampi(int(ceilf((std::min)({a.x, b.x, c.x}))), w);
        int r = clampi(int((std::max)({a.x, b.x, c.x})), w - 1);
        int t = clampi(int(ceilf((std::min)({a.y, b.y, c.y}))), h);
        int bottom = clampi(int((std::max)({a.y, b.y, c.y})), h - 1);
        float dx = v.y / det, dy = -v.x / det, ex = -u.y / det, ey = u.x / det;
        for (int j = t; j <= bottom; ++j)
        {
            float s = (l - a.x) * dx + (j - a.y) * dy, q = (l - a.x) * ex + (j - a.y) * ey;
            for (int i = l; i <= r; ++i, s += dx, q += ex)
            {
                if (s < -.0001f || q < -.0001f || s + q > 1.0001f)
                    continue;
                auto &p = surface[j * w + i];
                m.depth = a.z + s * u.z + q * v.z;
                if (m.depth <= p.depth)
                    continue;
                if (m.glass)
                {
                    float k = (i + .38f * j) / w;
                    p.glass = BYTE(m.glass + 21 * sat(1 - fabsf(k - .37f) * 6) + 9 * sat(1 - fabsf(k - .55f) * 60) +
                                   11 * (1.f - float(j) / h));
                }
                else
                    p = m;
            }
        }
    }
    // Flat shading, cool rim light and proximity to the header-lit fans.
    void face(V a, V b, V c, V d, Mat m)
    {
        V normal = (b - a).cross(c - a).unit(), center = (a + c) * .5f;
        if (normal.dot(eye * 1550 - center) < 0)
            normal = normal * -1;
        float key = sat(normal.dot({-.36f, .85f, .38f})), rim = sat(normal.dot({.86f, .36f, -.35f}));
        float shine = powf(sat(normal.dot((eye + V{-.45f, .8f, .38f}).unit())), 26);
        V color = rgb(m.base) * (.39f + .88f * key + .42f * rim) + V{41, 47, 57} * shine;
        float f = sat((fabsf(center.x) - 95) / 120) + sat((center.y - 85) / 140);
        // Reflected header light on the sleeved tubes, RAM shells and GPU backplate.
        if (m.base == 0xa4b5c2 || m.base == 0xa7b4be)
            f = 2.6f;
        if (m.base == 0xa0acb8)
            f = 1.9f;
        Sample s{0,
                 pack(color),
                 BYTE(m.source),
                 BYTE(100 * m.gain),
                 BYTE(neutral || center.y > 166 ? 0 : 43 * f),
                 BYTE(m.source == 99 ? 7 : 0)};
        a = project(a);
        b = project(b);
        c = project(c);
        d = project(d);
        tri(a, b, c, s);
        tri(a, c, d, s);
    }
    void plate(V p, V a, V b, Mat m)
    {
        face(p - a - b, p + a - b, p + a + b, p - a + b, m);
    }
    void block(V p, V a, V b, V c, Mat m)
    {
        for (int i = 0; i < 3; i++)
        {
            float side = a.dot(eye * 1550 - p);
            if (fabsf(side) > a.dot(a))
                plate(p + (side > 0 ? a : a * -1), b, c, m);
            V t = a;
            a = b;
            b = c;
            c = t;
        }
    }
    void box(float x, float y, float z, float a, float b, float c, Mat m)
    {
        block({x, y, z}, X * (a * .5f), Y * (b * .5f), Z * (c * .5f), m);
    }
    void ring(V p, V n, float outer, float inner, float thick, Mat m, int count = 48)
    {
        V a = (fabsf(n.x) > .9f ? Z : X), b = n.cross(a), z = n * (thick * .5f), u = a;
        for (int i = 1; i <= count; i++)
        {
            float angle = 2 * pi * i / count;
            V v = a * cosf(angle) + b * sinf(angle);
            V front = p + (n.dot(eye * 1550 - p) > 0 ? z : z * -1);
            face(front + u * outer, front + v * outer, front + v * inner, front + u * inner, m);
            face(p + u * outer - z, p + v * outer - z, p + v * outer + z, p + u * outer + z, m);
            if (inner > 0)
                face(p + u * inner - z, p + v * inner - z, p + v * inner + z, p + u * inner + z, m);
            u = v;
        }
    }
    void cable(V a, V b, V c, V d, float radius, Mat m)
    {
        V prev[12]{}, axis = Z;
        for (int i = 0; i <= 36; i++)
        {
            float t = i / 36.f, s = 1 - t;
            V p = a * (s * s * s) + b * (3 * t * s * s) + c * (3 * t * t * s) + d * (t * t * t);
            V tangent = ((b - a) * (s * s) + (c - b) * (2 * s * t) + (d - c) * (t * t)).unit();
            V v = tangent.cross(axis).unit();
            axis = v.cross(tangent).unit();
            V next[12];
            for (int j = 0; j < 12; j++)
                next[j] = p + (axis * cosf(pi * j / 6) + v * sinf(pi * j / 6)) * radius;
            if (i)
                for (int j = 0; j < 12; j++)
                {
                    int k = (j + 1) % 12;
                    face(prev[j], prev[k], next[k], next[j], m);
                }
            std::copy_n(next, 12, prev);
        }
    }
    void fan(V p, V n, float size, bool controlled)
    {
        V a = fabsf(n.x) > .9f ? Z : X, b = n.cross(a);
        float r = size * .5f;
        Mat shell(0xdce1e7);
        Mat diffuser(0x79828a, controlled ? 2 : 0, controlled ? .54f : 0);
        // Square corners, round bore, recessed fasteners and swept vanes.
        for (int k = 0; k < 64; k++)
        {
            float t = k * pi / 32, u = (k + 1) * pi / 32;
            V v = a * cosf(t) + b * sinf(t), next = a * cosf(u) + b * sinf(u);
            V e = v * (r / (std::max)(fabsf(cosf(t)), fabsf(sinf(t))));
            V f = next * (r / (std::max)(fabsf(cosf(u)), fabsf(sinf(u))));
            V q = p + n * 12;
            face(q + v * (r - 4), q + e, q + f, q + next * (r - 4), shell);
            face(q + e, q + f, q + f - n * 24, q + e - n * 24, shell);
        }
        for (int i : {-1, 1})
            for (int j : {-1, 1})
            {
                V q = p + (a * float(i) + b * float(j)) * (r - 7);
                ring(q + n * 12, n, 4, 0, 1, silver, 12);
                ring(q + n * 13, n, 2, 0, 1, edge, 6);
            }
        ring(p, n, r - 3, r - 6, 24, shell, 64);
        ring(p + n * 11, n, r - 5, r - 7, 2, diffuser, 64);
        int plane = 30 + int(rotors.size());
        rotors.push_back({p, a, b, r, controlled});
        ring(p, n, r - 7, 17, 1, {0x606977, plane, controlled ? (n.x ? .53f : .26f) : 0}, 72);
        if (n.x == 0)
            for (int i = 0; i < 4; i++)
            {
                auto spoke = [&](float t, float side) {
                    float angle = i * pi * .5f + .88f * t;
                    return p + n * 11 + (a * cosf(angle) + b * sinf(angle)) * (16 + (r - 21) * t) +
                           (a * sinf(angle) - b * cosf(angle)) * side;
                };
                for (int j = 0; j < 12; j++)
                {
                    float t = j / 12.f, u = t + 1 / 12.f;
                    face(spoke(t, -2.2f), spoke(t, 2.2f), spoke(u, 2.2f), spoke(u, -2.2f), shell);
                }
            }
        ring(p, n, 19, 0, 21, shell);
        ring(p + n * 11, n, 17, 0, 2, black);
        for (int i : {-1, 1})
        {
            V q = p + n * 12.5f + a * (i * 5.f);
            plate(q, a * 1.8f, b * 5, silver);
            plate(q + b * 5, a * 4.5f, b * 1.4f, silver);
        }
    }
    void model();
    void geometry(int width, int height, bool moving = false);
    void light(double seconds, double fanSeconds = -1);
};
void Renderer::model()
{
    const Mat white(0xe8edf1), pearl(0xcbd5dc);
    // Dual-chamber chassis. The front and side glass meet without a corner post.
    box(0, 0, -109, 492, 460, 9, pearl);
    box(-241, 0, 0, 10, 458, 218, white);
    box(-239, 0, 108, 14, 440, 14, white);
    box(240, 0, -100, 12, 440, 26, white);
    box(246, 0, 112, 2, 435, 3, 0x99ced3);
    for (int i : {-1, 1})
    {
        box(0, i * 222.f, 0, 494, 16, 230, white);
        box(0, i * 215.f, 113, 492, 2, 3, pearl);
        for (int j : {-1, 1})
        {
            box(i * 191.f, -236, j * 79.f, 78, 13, 49, white);
            box(i * 191.f, -244, j * 79.f, 72, 5, 40, black);
        }
    }
    for (int i = 0; i < 29; i++)
        for (int j = 0; j < 32; j++)
            box(-235, 17 + i * 6.f, -91 + j * 6.f, 2, 3, 3, edge);
    for (int j = 0; j < 8; j++)
    {
        box(-234, -163 + j * 18.f, 8, 4, 16, 144, pearl);
        for (int i = 0; i < 23; i++)
            box(-231, -163 + j * 18.f, -57 + 6.f * i, 2, 8, 3, edge);
    }
    box(166, -4, -101, 128, 399, 1, edge);
    for (int i = 0; i < 70; i++)
        box(-210 + i * 6.f, 230, 0, 3, 1, 162, edge);
    ring({225, 231, 67}, Y, 8, 0, 2, edge);
    ring({225, 233, 67}, Y, 7, 6, 1, white);
    for (int j = 0; j < 3; j++)
        box(225, 231, 29 - j * 25.f, 7, 2, 16, black);

    // Z790 PCB, VRM heatsinks, sockets, capacitors and traces.
    box(-55, 0, -88, 294, 358, 8, pcb);
    for (int j = 0; j < 20; j++)
    {
        box(-182 + j * 12.f, -162, -80, 8, 10, 7, iron);
        box(-180 + j * 12.f, -162, -75, 1, 6, 3, silver);
    }
    for (int j = 0; j < 5; j++)
        cable({-157 + j * 5.f, -167, -73}, {-152 + j * 5.f, -183, -36}, {-119 + j * 5.f, -188, -69},
              {-104 + j * 5.f, -197, -104}, 2, black);
    for (int j = 0; j < 27; j++)
    {
        box(-60 + j * 5.f, -71, -83, 1, 95, 1, iron);
        box(-188 + j * 10.f, 162, -81, 7, 9, 6, edge);
    }
    for (int j = 0; j < 4; j++)
    {
        box(-104, -114 + j * 22.f, -79, 155, 8, 12, edge);
        box(-104, -114 + j * 22.f, -72, 149, 4, 2, black);
    }
    box(-163, 87, -65, 60, 139, 40, iron);
    box(-70, 150, -70, 108, 31, 26, iron);
    for (int j = 0; j < 19; j++)
    {
        box(-117 + j * 5.f, 150, -53, 2, 28, 10, edge);
        block({-163, 26 + j * 6.5f, -44}, X * 23 + Y * 8, Y * 1.5f, Z * 2, edge);
        ring({-124, 31 + j * 6.f, -73}, Z, 2.8f, 0, 14, silver, 10);
    }
    for (int j = 0; j < 3; j++)
    {
        box(54, -110 + j * 27.f, -74, 62, 24, 17, iron);
        for (int k = 0; k < 5; k++)
            box(54, -119 + j * 27.f + k * 4, -64, 57, 2, 2, edge);
    }
    for (int i : {-1, 1})
        for (int j : {-1, 1})
        {
            V p{-67 + i * 38.f, 73 + j * 38.f, -59};
            ring(p, Z, 6, 0, 42, iron, 12);
            ring(p + Z * 22, Z, 4, 0, 4, silver, 12);
        }
    // Neutral circular LCD and white housing. No simulated sensor readings.
    neutral = true;
    V pump{-61, 77, -17};
    ring(pump - Z * 30, Z, 36, 0, 63, white, 72);
    ring(pump + Z * 3, Z, 36, 30, 5, white, 72);
    ring(pump + Z * 5, Z, 30, 0, 2, black, 72);
    ring(pump + Z * 6, Z, 27, 26.5f, 1, iron, 72);
    cable({-62, 112, -44}, {-66, 136, -33}, {-41, 162, -72}, {-46, 184, -85}, 2, black);
    neutral = false;
    // White heat spreaders with black channels and twelve individual windows.
    for (int i = 0; i < 4; i++)
        box(-9 + i * 14.f, 80, -75, 12, 158, 20, black);
    for (int i = 0; i < 2; i++)
    {
        float x = 5 + i * 28.f;
        box(x, 80, -48, 16, 143, 72, 0xa7b4be);
        box(x, 80, -12, 17, 143, 6, white);
        box(x, 80, -8, 12, 136, 4, iron);
        for (int j = 0; j < 12; j++)
        {
            float y = 140.5f - j * 11.f;
            box(x, y, -4, 8, 7, 6, {0x262b33, 3 + i * 12 + j, 1.28f});
            box(x + 8, y, -34, 2, 6, 38, pearl);
            box(x + 7, y, -8, 1.5f, 4, 5, {0x242a2d, 3 + i * 12 + j, .85f});
        }
    }
    for (int j = 0; j < 10; j++)
    {
        float y = 72 + j * 3.6f;
        cable({74, y, -72}, {81, y, -2}, {119, y - 21, -27}, {101, y - 16, -109}, 1.8f, j % 3 ? black : iron);
    }
    // Only the three side intakes, three floor intakes and rear exhaust
    // follow the motherboard header. The NZXT radiator stays independent.
    for (int i = -1; i <= 1; i++)
    {
        fan({166, i * 134.f, -81}, Z, 133, true);
        fan({12 + i * 140.f, -201, 23}, Y, 139, true);
        neutral = true;
        fan({i * 134.f, 181, 26}, Y * -1, 133, false);
        neutral = false;
    }
    fan({-222, 88, 23}, X, 131, true);
    box(5, 204, 26, 427, 20, 143, white);
    for (int j : {-1, 1})
    {
        box(67.f * j, 181, 93, 3, 23, 2, edge);
        box(12 + 70.f * j, -201, 93, 2, 23, 2, pearl);
    }
    for (int j = -1; j <= 1; j++)
        for (int k = 0; k < 4; k++)
            box(j * 134.f, 176 + k * 3.f, 94, 106 - k * 6.f, 1, 1, pearl);
    for (int j = 0; j < 2; j++)
    {
        float x = -64 + 19.f * j, z = 74 - j * 22.f;
        ring({x, 39, -33}, Y, 8, 0, 16, pearl, 16);
        cable({x, 34, -33}, {x + 28, -32 - j * 11.f, 59}, {196 + 21.f * j, -15 - j * 14.f, z}, {211 + j * 10.f, 180, z},
              6.4f, 0xa4b5c2);
        ring({211 + j * 10.f, 184, z}, Y, 9, 0, 25, pearl, 16);
    }
    // Horizontal silver graphics card, backplate, fin stack, edge-lit badge.
    box(-35, -28, 0, 369, 6, 150, 0xa0acb8);
    for (int i = 0; i < 4; i++)
        for (int j : {-1, 1})
        {
            V q{-188 + 104.f * i, -24, 61.f * j};
            ring(q, Y, 3, 0, 1, edge, 12);
            ring(q + Y, Y, 1.6f, 0, 1, black, 6);
        }
    for (int j = 0; j < 5; j++)
        block({-160 + 8.f * j, -24, 4}, X * 2, Y * .5f, Z * 47 + X * 24, edge);
    for (int j = 0; j < 3; j++)
        block({-51 + 13.f * j, -24, 4}, X * 4, Y * .5f, Z * 17 + X * 9, edge);
    for (int j = 0; j < 2; j++)
        box(-50, -24, -46 + j * 100.f, 141, 1, 1, edge);
    box(-35, -33, 0, 369, 4, 148, black);
    box(-35, -56, 0, 369, 42, 142, iron);
    for (int i = 0; i < 92; i++)
        box(-195 + i * 3.7f, -53, 72, 1.3f, 33, 8, edge);
    for (int i = 0; i < 24; i++)
        box(39 + i * 4.f, -24, 4, 2, 2, 97, iron);
    box(-35, -80, 1, 369, 13, 152, silver);
    for (int i = 0; i < 3; i++)
    {
        V p{-142 + i * 114.f, -87, 0};
        ring(p, Y, 53, 0, 2, black);
        for (int k = 0; k < 11; k++)
        {
            float a = k * 2 * pi / 11;
            V u = X * cosf(a) + Z * sinf(a), v = Y.cross(u);
            plate(p - Y * 2 + u * 31, u * 18 + v * 7, v * 6, iron);
        }
        ring(p - Y * 2, Y, 14, 0, 4, edge);
    }
    box(-204, -55, 78, 34, 53, 7, white);
    box(142, -56, 5, 12, 51, 151, pearl);
    box(-35, -33, 77, 369, 8, 8, white);
    box(-35, -76, 77, 369, 19, 8, white);
    block({-138, -76, 82}, X * 43, X * -7 + Y * 9, Z, edge);
    const char *badge[] = {"01110 1111 11110 01110", "10001 1000 10001 10001", "11111 1110 11110 10001",
                           "10001 1000 10100 10001", "10001 1111 10010 01110"};
    for (int j = 0; j < 5; j++)
        for (int i = 0; i < 22; i++)
            if (badge[j][i] == '1')
                box(-160 + i * 2.f, -71.8f - j * 2.1f, 84, 2.05f, 2.15f, 2, {0x232833, 1, 1.6f});
    // Printed lettering on the unlit silver lower rail.
    const BYTE print[][7] = {{14, 17, 16, 23, 17, 17, 14}, {31, 16, 16, 30, 16, 16, 31},
                             {31, 16, 16, 30, 16, 16, 16}, {14, 17, 17, 17, 17, 17, 14},
                             {30, 17, 17, 30, 20, 18, 17}, {14, 17, 16, 16, 16, 17, 14},
                             {31, 16, 16, 30, 16, 16, 31}, {},
                             {30, 17, 17, 30, 20, 18, 17}, {31, 4, 4, 4, 4, 4, 4},
                             {17, 17, 10, 4, 10, 17, 17}};
    for (int letter = 0; letter < 11; letter++)
        for (int j = 0; j < 7; j++)
            for (int k = 0; k < 5; k++)
                if (print[letter][j] & (16 >> k))
                    box(-9 + letter * 10.f + k * 1.55f, -71 + j * -1.65f, 81.5f, 1.6f, 1.7f, 1, black);
    // Braided black power leads fold over the backplate toward the tray.
    box(-46, -40, 80, 37, 17, 21, black);
    for (int i = 0; i < 8; i++)
    {
        float x = -59 + i * 3.7f;
        cable({x, -41, 88}, {x + 18, -26, 115}, {x + 109, -3, 15}, {x + 139, -13, -98}, 1.9f, i % 3 ? black : iron);
    }
    block({8, -19, 55}, X * 17, X * 9 - Z * 15, Y * 6, black);
    plate(Z * 113, X * 246, Y * 214, {0, 99});
    plate(X * 246, Z * 112, Y * 214, {0, 99});
}
void Renderer::geometry(int width, int height, bool moving)
{
    aa = !moving && width * height <= 640000 ? 2 : 1;
    w = width * aa;
    h = height * aa;
    bw = (width + 3) / 4;
    bh = (height + 3) / 4;
    pixels.resize(width * height);
    firstFrame = true;
    emissionGrid.assign(bw * bh, {});
    for (auto &box : bounds)
        box = {width, height, 0, 0};
    surface.assign(w * h, {});
    eye = {sinf(yaw) * cosf(pitch), sinf(pitch), cosf(yaw) * cosf(pitch)};
    right = {cosf(yaw), 0, -sinf(yaw)};
    up = eye.cross(right);
    scale = 1550 * zoom * (std::min)(w / 585.f, h / 620.f);
    rotors.clear();
    vanes.clear();
    model();
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
            auto &p = surface[y * w + x];
            if (!p.depth)
            {
                float u = float(x) / w - .5f, v = float(y) / h - .5f;
                float a = sat(1 - 2 * u * u - 1.7f * v * v);
                float dy = v - 245 * scale / (1550 * h);
                float pool = expf(-u * u * 5 - dy * dy * 43);
                float shadow = expf(-u * u * 10 - dy * dy * 210);
                p.base = pack((V{6, 8, 13} + V{26, 34, 48} * (a * a) + V{24, 28, 36} * pool) * (1 - .92f * shadow));
                continue;
            }
            if (p.id >= 30)
            {
                const auto &rotor = rotors[p.id - 30];
                if (x % aa == 0 && y % aa == 0)
                {
                    float distance = 1 / p.depth;
                    V local = eye * (1550 - distance) + right * ((x - w * .5f) * distance / scale) +
                              up * ((h * .5f - y) * distance / scale) - rotor.center;
                    float a = local.dot(rotor.a), b = local.dot(rotor.b);
                    float t = (sqrtf(a * a + b * b) - 13) / (rotor.radius - 21);
                    float angle = atan2f(b, a) - .78f * t * t;
                    vanes.push_back({(y / aa) * width + x / aa, 0, BYTE(int(angle * (9 * 128 / pi)) & 255)});
                }
                p.id = rotor.controlled ? 2 : 0;
            }
            if (p.id)
            {
                auto &box = bounds[p.id];
                const LONG col = x / aa, row = y / aa;
                box.left = (std::min)(box.left, col);
                box.right = (std::max)(box.right, col + 1);
                box.top = (std::min)(box.top, row);
                box.bottom = row + 1;
            }
            float occlusion = 0;
            for (int r : {3, 11, 29})
                for (int k : {-1, 1})
                    for (int j : {-1, 1})
                    {
                        int xx = x + r * k * aa, yy = y + r * j * aa;
                        if (xx < 0 || xx >= w || yy < 0 || yy >= h)
                            continue;
                        float delta = (surface[yy * w + xx].depth - p.depth) * 2400000;
                        occlusion += sat(delta / r - 1) * sat(1 - delta / 145);
                    }
            p.base = pack(rgb(p.base) * (1 - .052f * occlusion) + V{.76f, .88f, 1} * float(p.glass));
        }
}
void Renderer::light(double seconds, double fanSeconds)
{
    if (fanSeconds < 0)
        fanSeconds = seconds;
    if (!firstFrame)
        for (const auto &v : vanes)
            pixels[v.index] = v.base;
    V colors[27]{};
    int width = w / aa, height = h / aa;
    RECT changed{};
    const RECT frame{0, 0, width, height};
    if (firstFrame)
        changed = frame;
    for (int id = 1; id <= 26; ++id)
    {
        DWORD value =
            id <= 2 ? previewColor(id - 1, 0, 0, seconds) : previewColor(2, (id - 3) / 12, (id - 3) % 12, seconds);
        colors[id] = rgb(value);
        if (value != lastColor[id])
        {
            // Header light also spills onto unlit chassis surfaces.
            if (id == 2)
                changed = frame;
            else
                UnionRect(&changed, &changed, &bounds[id]);
            lastColor[id] = value;
        }
    }
    firstFrame = false;
    if (IsRectEmpty(&changed))
        return spin(fanSeconds);
    // Each bloom cell covers 4x4 pixels. Include the complete blur support
    // and an extra cell for interpolation, then align to whole cells.
    constexpr int haloPixels = 4 * (1 + 2 + 5 + 8 + 1);
    int left = clampi(changed.left - haloPixels, width) & ~3;
    int top = clampi(changed.top - haloPixels, height) & ~3;
    int rightEdge = clampi((changed.right + haloPixels + 3) & ~3, width);
    int bottom = clampi((changed.bottom + haloPixels + 3) & ~3, height);
    for (int row = top / 4; row < (bottom + 3) / 4; ++row)
        std::fill(emissionGrid.begin() + row * bw + left / 4, emissionGrid.begin() + row * bw + (rightEdge + 3) / 4,
                  V{});
    float inv = 1.f / (aa * aa);
    for (int y = top; y < bottom; y++)
        for (int x = left; x < rightEdge; x++)
        {
            V total{}, luminous{};
            for (int j = 0; j < aa; j++)
                for (int i = 0; i < aa; i++)
                {
                    auto &p = surface[(y * aa + j) * w + x * aa + i];
                    V emission = colors[p.id] * (p.power * .01f);
                    total = total + rgb(p.base) + emission + colors[2] * (p.spill * .0026f);
                    luminous = luminous + emission;
                }
            pixels[y * width + x] = pack(total * inv);
            auto &g = emissionGrid[(y / 4) * bw + x / 4];
            g = g + luminous * (inv / 16);
        }
    glow = emissionGrid;
    tmp.resize(bw * bh);
    // Separable box filters approximate a bright local halo and a broader glow.
    for (int radius : {1, 2, 5, 8})
    {
        for (int axis = 0; axis < 2; axis++)
        {
            int rows = axis ? bw : bh, cols = axis ? bh : bw, stride = axis ? bw : 1;
            for (int j = 0; j < rows; j++)
            {
                int start = axis ? j : j * bw;
                // A float sliding sum leaves faint negative tails outside the
                // filter footprint, causing distant pixels to flicker by 1.
                double red = 0, green = 0, blue = 0;
                const double invSize = 1. / (2 * radius + 1);
                for (int i = -radius; i < cols; i++)
                {
                    if (i + radius < cols)
                    {
                        const V &add = glow[start + (i + radius) * stride];
                        red += add.x;
                        green += add.y;
                        blue += add.z;
                    }
                    if (i > radius)
                    {
                        const V &remove = glow[start + (i - radius - 1) * stride];
                        red -= remove.x;
                        green -= remove.y;
                        blue -= remove.z;
                    }
                    if (i >= 0)
                        tmp[start + i * stride] = {float(red * invSize), float(green * invSize), float(blue * invSize)};
                }
            }
            glow.swap(tmp);
        }
        if (radius != 2 && radius != 8)
            continue;
        for (int y = top; y < bottom; y++)
            for (int x = left; x < rightEdge; x++)
            {
                int a = x / 4, b = y / 4, c = clampi(a + 1, bw - 1), d = clampi(b + 1, bh - 1);
                float u = (x % 4) * .25f, v = (y % 4) * .25f;
                V halo = (glow[b * bw + a] * (1 - u) + glow[b * bw + c] * u) * (1 - v) +
                         (glow[d * bw + a] * (1 - u) + glow[d * bw + c] * u) * v;
                auto &p = pixels[y * width + x];
                p = pack(rgb(p) + halo * (radius == 2 ? .46f : .65f));
            }
    }
    spin(fanSeconds);
}
} // namespace caseview

namespace caseview
{
struct Window
{
    Renderer view;
    HWND handle = nullptr;
    POINT last{};
    ULONGLONG epoch = GetTickCount64();
    ULONGLONG pausedAt = 0, pauseDuration = 0;
    bool moving = false, dirty = true, relight = true, ticking = false;
    bool visible() const
    {
        HWND owner = GetWindow(handle, GW_OWNER);
        return IsWindowVisible(handle) && !IsIconic(handle) && (!owner || (!IsIconic(owner) && IsWindowVisible(owner)));
    }
    void sync(bool show = true)
    {
        bool active = show && visible() && (!pausedAt || previewAnimated());
        if (active && !ticking)
            ticking = SetTimer(handle, 1, 67, nullptr) != 0;
        if (!active && ticking)
        {
            KillTimer(handle, 1);
            ticking = false;
        }
        relight = true;
        if (show && visible())
            InvalidateRect(handle, nullptr, FALSE);
    }
    void camera()
    {
        dirty = true;
        InvalidateRect(handle, nullptr, FALSE);
    }
    void paint(HDC dc)
    {
        RECT area{};
        GetClientRect(handle, &area);
        int width = area.right, height = area.bottom;
        if (!visible() || width < 1 || height < 1)
            return;
        // Bound memory and work independently of monitor DPI.
        float ratio = (std::min)(1.f, 1050.f / (std::max)(width, height));
        int sw = (std::max)(1, int(width * ratio)), sh = (std::max)(1, int(height * ratio));
        if (dirty || sw != view.w / view.aa || sh != view.h / view.aa)
        {
            view.geometry(sw, sh, moving);
            dirty = false;
            relight = true;
        }
        if (relight)
        {
            ULONGLONG now = GetTickCount64();
            view.light((now - epoch) * .001, ((pausedAt ? pausedAt : now) - epoch - pauseDuration) * .001);
            relight = false;
        }
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), sw, -sh, 1, 32, BI_RGB};
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        StretchDIBits(dc, 0, 0, width, height, 0, 0, sw, sh, view.pixels.data(), &info, DIB_RGB_COLORS, SRCCOPY);
    }
};
RECT fitPreview(RECT parent, RECT r, UINT dpi)
{
    int height = (std::min)(MulDiv(780, dpi, 96), int(r.bottom - r.top));
    int leftRoom = parent.left - r.left - 10, rightRoom = r.right - parent.right - 10;
    int available = (std::max)(leftRoom, rightRoom);
    int width = (std::min)({height * 93 / 100, int(r.right - r.left), (std::max)(300, available)});
    height = (std::min)(height, width * 100 / 93);
    int left = rightRoom >= leftRoom ? parent.right + 10 : parent.left - width - 10;
    left = std::clamp<int>(left, r.left, r.right - width);
    int top = std::clamp<int>((parent.top + parent.bottom - height) / 2, r.top, r.bottom - height);
    return {left, top, left + width, top + height};
}
std::unique_ptr<Window> window;
LRESULT CALLBACK proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    if (!window)
        return DefWindowProcW(hwnd, message, wp, lp);
    auto &s = *window;
    if (message == WM_NCCREATE)
        s.handle = hwnd;
    if (hwnd != s.handle)
        return DefWindowProcW(hwnd, message, wp, lp);
    switch (message)
    {
    case WM_ERASEBKGND:
        return 1;
    case WM_SHOWWINDOW:
        if (!wp)
            s.sync(false);
        break;
    case WM_WINDOWPOSCHANGED:
        if (reinterpret_cast<WINDOWPOS *>(lp)->flags & SWP_SHOWWINDOW)
            s.sync();
        break;
    case WM_SIZE:
        s.sync(wp != SIZE_MINIMIZED);
        return 0;
    case WM_TIMER:
        if (wp == 1 && s.ticking)
            s.sync();
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        try
        {
            s.paint(dc);
        }
        catch (const std::bad_alloc &)
        {
            s.sync(false);
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
        s.last = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        SetCapture(hwnd);
        s.moving = true;
        return 0;
    case WM_MOUSEMOVE:
        if (s.moving && GetCapture() == hwnd)
        {
            POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            s.view.yaw -= (p.x - s.last.x) * .007f;
            s.view.pitch = std::clamp(s.view.pitch + (p.y - s.last.y) * .007f, -1.45f, 1.45f);
            s.last = p;
            s.camera();
        }
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == hwnd)
            ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        s.moving = false;
        s.camera();
        return 0;
    case WM_MOUSEWHEEL:
        s.view.zoom = std::clamp(s.view.zoom * powf(1.115f, GET_WHEEL_DELTA_WPARAM(wp) / 120.f), .48f, 3.8f);
        s.camera();
        return 0;
    case WM_LBUTTONDBLCLK:
        s.view.yaw = .36f;
        s.view.pitch = .19f;
        s.view.zoom = .93f;
        s.camera();
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_SPACE && !(lp & (1L << 30)))
        {
            ULONGLONG now = GetTickCount64();
            if (s.pausedAt)
            {
                s.pauseDuration += now - s.pausedAt;
                s.pausedAt = 0;
            }
            else
                s.pausedAt = now;
            s.sync();
            return 0;
        }
        if (wp == VK_ESCAPE)
        {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    case WM_NCDESTROY:
        s.sync(false);
        window.reset();
        break;
    }
    return DefWindowProcW(hwnd, message, wp, lp);
}
} // namespace caseview

void closeCasePreview()
{
    if (caseview::window)
        DestroyWindow(caseview::window->handle);
}
void updateCasePreview(HWND owner)
{
    if (caseview::window && GetWindow(caseview::window->handle, GW_OWNER) == owner)
        caseview::window->sync();
}
void openCasePreview(HWND owner)
{
    using namespace caseview;
    if (window)
    {
        ShowWindow(window->handle, SW_RESTORE);
        window->sync();
        return;
    }
    WNDCLASSW wc{};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    wc.hIcon = (HICON)SendMessageW(owner, WM_GETICON, ICON_SMALL, 0);
    wc.lpszClassName = L"LightControlRoom.Case3D";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return;
    RECT parent{};
    GetWindowRect(owner, &parent);
    MONITORINFO mi{sizeof(MONITORINFO)};
    GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mi);
    RECT r = mi.rcWork;
    RECT placement = fitPreview(parent, r, GetDpiForWindow(owner));
    window = std::make_unique<Window>();
    HWND hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW, wc.lpszClassName,
        L"3D preview   \u00b7   Space: pause fans   \u00b7   Drag: orbit   \u00b7   Wheel: zoom   \u00b7   Double-click: reset",
        WS_OVERLAPPEDWINDOW, placement.left, placement.top, placement.right - placement.left,
        placement.bottom - placement.top, owner, nullptr, wc.hInstance, nullptr);
    if (!hwnd)
    {
        window.reset();
        return;
    }
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof dark);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    if (window)
        window->sync();
}
