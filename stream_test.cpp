// Compile and run only in build/stream-test. This executable is its own mock server.
#include <winsock2.h>
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <thread>
#include <cassert>
namespace fs = std::filesystem;
using namespace std;
fs::path exe;
struct Lighting {};
string config(int group) { assert(group == 2); return "mock"; }
struct Temp
{
    fs::path dir;
    ~Temp() { fs::remove_all(dir); }
};
DWORD animationColor(const Lighting &, int stick, int led, double)
{
    return 0x112233 + (stick << 16) + led;
}
#define LCR_STREAM_TEST
#include "stream.h"

using Bytes = vector<BYTE>;
void put(Bytes &out, DWORD v, int n = 4)
{
    while (n--)
    {
        out.push_back(BYTE(v));
        v >>= 8;
    }
}
void str(Bytes &out, const string &s)
{
    put(out, DWORD(s.size() + 1), 2);
    out.insert(out.end(), s.c_str(), s.c_str() + s.size() + 1);
}
Bytes description(DWORD device, bool direct, const string &test)
{
    Bytes b(4);
    put(b, 1);
    str(b, test == "wrong" ? "Other" : "Corsair Dominator Platinum RGB DDR5");
    str(b, "Corsair");
    str(b, "description");
    str(b, "1.2");
    str(b, "");
    str(b, "I2C " + to_string(test == "duplicate" ? 0 : device));
    put(b, 2, 2);
    put(b, direct && test != "inactive" ? 0 : 1);
    for (int mode = 0; mode < 2; ++mode)
    {
        str(b, mode || test == "custom" ? "Custom" : "Direct");
        put(b, mode);
        put(b, test == "flags" ? 0 : 32);
        b.resize(b.size() + 24);
        put(b, 1);
        put(b, 0, 2);
    }
    put(b, 1, 2);
    str(b, "Corsair DRAM");
    put(b, 1);
    for (int i = 0; i < 3; ++i)
        put(b, 12);
    put(b, 0, 2);
    put(b, test == "short" ? 11 : 12, 2);
    for (int i = 0; i < 12; ++i)
    {
        str(b, "LED " + to_string(i));
        put(b, i);
    }
    put(b, 12, 2);
    b.resize(b.size() + 48);
    DWORD n = DWORD(b.size());
    memcpy(b.data(), &n, 4);
    if (test == "truncated")
        b.pop_back();
    return b;
}
int mock(int argc, wchar_t **argv)
{
    using namespace ramstream;
    if (argc != 11 || wstring(argv[8]) != L"127.0.0.1" || managedServerPid() != GetCurrentProcessId())
        return 10;
    string cfg;
    ifstream("OpenRGB.json") >> cfg;
    if (cfg != "mock")
        return 11;
    char testName[64]{};
    GetEnvironmentVariableA("LCR_TEST", testName, sizeof testName);
    string test = testName;
    HANDLE proof = OpenEventW(EVENT_MODIFY_STATE, FALSE, L"Local\\LcrMockProof");
    Winsock wsa;
    Socket listener;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(USHORT(_wtoi(argv[10])));
    if (bind(listener.fd, (sockaddr *)&addr, sizeof addr) || listen(listener.fd, 1))
        return 12;
    if (test == "cancel")
    {
        SetEvent(proof);
        Sleep(INFINITE);
    }
    Sleep(120);
    fs::create_directory("logs");
    ofstream("logs/mock.log") << "[INFO] |                Detection completed                 |" << endl;
    SOCKET s = accept(listener.fd, nullptr, nullptr);
    bool active[2]{};
    int frames = 0;
    for (;;)
    {
        DWORD h[4]{};
        if (recv(s, (char *)h, 16, MSG_WAITALL) != 16 || h[0] != 0x4247524f || h[1] > 1 || h[3] > 54)
            return 13;
        Bytes payload(h[3]);
        if (h[3] && recv(s, (char *)payload.data(), int(h[3]), MSG_WAITALL) != int(h[3]))
            return 14;
        DWORD d = h[1], id = h[2];
        Bytes reply;
        if (id == 40 || id == 1)
        {
            if (payload != Bytes{1,0,0,0})
                return 15;
            if (id == 40)
                put(reply, 6);
            else
                reply = description(d, active[d], d ? test : "");
        }
        else if (id == 0 && payload.empty())
            put(reply, test == "count" ? 3 : 2);
        else if (id == 1100 && payload.empty())
        {
            if (test != "ok" && test != "inactive" && test != "disconnect")
                ResetEvent(proof);
            active[d] = true;
            continue;
        }
        else if (id == 1050 && active[0] && active[1])
        {
            Bytes expected{54,0,0,0,12,0};
            for (int i = 0; i < 12; ++i)
                put(expected, 0x332211 + (i << 16) + d);
            if (expected != payload || int(d) != frames % 2)
                return 16;
            if (++frames == 6)
            {
                SetEvent(proof);
                if (test == "disconnect")
                    return 0;
            }
            continue;
        }
        else
            return 17;
        if ((test == "count" && id == 0) || (id == 1 && d && (test != "inactive" || active[d]) &&
            test != "ok" && test != "disconnect"))
            SetEvent(proof);
        h[3] = DWORD(reply.size());
        send(s, (char *)h, 9, 0);
        send(s, (char *)h + 9, 7, 0);
        send(s, (char *)reply.data(), int(reply.size()), 0);
    }
}
int wmain(int argc, wchar_t **argv)
{
    if (argc > 1)
        return mock(argc, argv);
    assert(fs::current_path().filename() == L"stream-test" && fs::current_path().parent_path().filename() == L"build");
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    exe = path;
    SetEnvironmentVariableW(L"TMP", fs::current_path().c_str());
    HANDLE proof = CreateEventW(nullptr, TRUE, FALSE, L"Local\\LcrMockProof");
    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    for (string test : {"ok","cancel","count","wrong","short","custom","flags","inactive","truncated","duplicate","disconnect"})
    {
        printf("%s ", test.c_str());
        fflush(stdout);
        ResetEvent(proof);
        ResetEvent(stop);
        ResetEvent(ready);
        SetEnvironmentVariableA("LCR_TEST", test.c_str());
        int rc = -1;
        thread worker([&]{ rc = streamRam({}, stop, ready); if (rc) fprintf(stderr, "line %d ", ramstream::failureLine); });
        bool seen = WaitForSingleObject(proof, 3500) == WAIT_OBJECT_0;
        bool clean = test == "ok" || test == "cancel";
        if (clean)
        {
            assert(managedServerPid() && seen);
            SetEvent(stop);
        }
        worker.join();
        assert(seen && !managedServerPid() && rc == (clean ? 0 : 4));
        assert((WaitForSingleObject(ready, 0) == WAIT_OBJECT_0) == (test == "ok" || test == "disconnect"));
    }
    SetEvent(stop);
    assert(streamRam({}, stop, ready) == 0 && !managedServerPid());
    for (const auto &e : fs::directory_iterator(fs::current_path()))
        assert(e.path().filename().wstring().find(L"LCR-stream-") != 0);
    CloseHandle(stop);
    CloseHandle(ready);
    CloseHandle(proof);
    puts("PASS");
}
