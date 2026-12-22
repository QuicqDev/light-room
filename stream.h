#pragma once
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <chrono>
#pragma comment(lib, "Ws2_32.lib")
#pragma comment(lib, "Iphlpapi.lib")

extern DWORD animationColor(const Lighting &, int, int, double);

namespace ramstream
{
#ifdef LCR_STREAM_TEST
constexpr wchar_t jobName[] = L"Local\\LightControlRoom.MockStream.v1";
#else
constexpr wchar_t jobName[] = L"Local\\LightControlRoom.RamStream.v1";
#endif
struct Failure {};
struct Stopped {};
thread_local int failureLine = 0;
void requireAt(bool ok, int line)
{
    if (!ok)
    {
        failureLine = line;
        throw Failure{};
    }
}
#define LCR_STREAM_CHECK(condition) requireAt((condition), __LINE__)
void pauseFor(HANDLE stop, DWORD ms)
{
    DWORD state = WaitForSingleObject(stop, ms);
    if (state == WAIT_OBJECT_0)
        throw Stopped{};
    LCR_STREAM_CHECK(state == WAIT_TIMEOUT);
}
struct Winsock
{
    Winsock()
    {
        WSADATA data{};
        LCR_STREAM_CHECK(WSAStartup(MAKEWORD(2, 2), &data) == 0);
    }
    ~Winsock() { WSACleanup(); }
};
struct Socket
{
    SOCKET fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    ~Socket() { closesocket(fd); }
};
struct Server
{
    HANDLE job = nullptr, process = nullptr;
    DWORD pid = 0;
    ~Server()
    {
        if (process)
        {
            TerminateJobObject(job, 0);
            WaitForSingleObject(process, 5000);
            CloseHandle(process);
        }
        if (job)
            CloseHandle(job);
    }
    void start(const fs::path &dir, USHORT port)
    {
        job = CreateJobObjectW(nullptr, jobName);
        LCR_STREAM_CHECK(job && GetLastError() != ERROR_ALREADY_EXISTS);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        LCR_STREAM_CHECK(SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits) != FALSE);

        // Atomically attach at creation, including if the elevated helper dies during startup.
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        vector<BYTE> storage(bytes);
        STARTUPINFOEXW info{};
        info.StartupInfo.cb = sizeof info;
        info.StartupInfo.dwFlags = STARTF_USESHOWWINDOW;
        info.StartupInfo.wShowWindow = SW_HIDE;
        info.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        wstring cmd = L"\"" + exe.wstring() + L"\" --noautoconnect --config \"" + dir.wstring() +
                      L"\" --loglevel 4 --server --server-host 127.0.0.1 --server-port " + to_wstring(port);
        PROCESS_INFORMATION pi{};
        LCR_STREAM_CHECK(InitializeProcThreadAttributeList(info.lpAttributeList, 1, 0, &bytes) != FALSE);
        BOOL ok = UpdateProcThreadAttribute(info.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST,
                                            &job, sizeof job, nullptr, nullptr) &&
                  CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                                 CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, dir.c_str(),
                                 &info.StartupInfo, &pi);
        DeleteProcThreadAttributeList(info.lpAttributeList);
        LCR_STREAM_CHECK(ok != FALSE);
        CloseHandle(pi.hThread);
        process = pi.hProcess;
        pid = pi.dwProcessId;
    }
};

// Check the listener and then the accepted connection. A port race must never
// redirect any SDK packets to a different instance.
bool ownsPort(DWORD pid, USHORT port, USHORT peer = 0)
{
    DWORD bytes = 0;
    vector<BYTE> data;
    for (;;)
    {
        DWORD result = GetExtendedTcpTable(data.data(), &bytes, FALSE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0);
        if (result == NO_ERROR)
            break;
        LCR_STREAM_CHECK(result == ERROR_INSUFFICIENT_BUFFER && bytes && bytes <= 16 * 1024 * 1024);
        data.resize(bytes);
    }
    auto table = reinterpret_cast<MIB_TCPTABLE_OWNER_PID *>(data.data());
    for (DWORD i = 0; i < table->dwNumEntries; ++i)
    {
        const auto &row = table->table[i];
        if (row.dwLocalPort != port || row.dwLocalAddr != htonl(INADDR_LOOPBACK))
            continue;
        if ((!peer && row.dwState == MIB_TCP_STATE_LISTEN) ||
            (peer && row.dwState == MIB_TCP_STATE_ESTAB && row.dwRemotePort == peer &&
             row.dwRemoteAddr == htonl(INADDR_LOOPBACK)))
            return row.dwOwningPid == pid;
    }
    return false;
}

// 8e16de2 starts listening before BeginDetection. Wait for the pinned
// completion marker before relying on controller count or device indices.
bool detectionComplete(const fs::path &dir)
{
    auto logs = dir / L"logs";
    if (!fs::is_directory(logs))
        return false;
    for (const auto &entry : fs::directory_iterator(logs))
    {
        ifstream log(entry.path());
        string line;
        while (getline(log, line))
            if (line.find("|                Detection completed") != string::npos)
                return true;
    }
    return false;
}

struct Reader
{
    const vector<BYTE> &data;
    size_t pos = 0;
    const BYTE *take(size_t n)
    {
        LCR_STREAM_CHECK(n <= data.size() - pos);
        pos += n;
        return data.data() + (pos - n);
    }
    template<class T> T number()
    {
        T v;
        memcpy(&v, take(sizeof v), sizeof v);
        return v;
    }
    DWORD word() { return number<DWORD>(); }
    WORD count() { return number<WORD>(); }
    string str()
    {
        WORD n = count();
        LCR_STREAM_CHECK(n > 0);
        auto p = reinterpret_cast<const char *>(take(n));
        LCR_STREAM_CHECK(p[n - 1] == 0 && !memchr(p, 0, n - 1));
        return string(p, n - 1);
    }
};

// Protocol 1 retains indexed controllers, vendor, and a compact description.
// The pinned Corsair driver lists Direct first only on supported firmware.
string validate(const vector<BYTE> &data, bool active)
{
    Reader r{data};
    LCR_STREAM_CHECK(r.word() == data.size() && r.word() == 1);
    LCR_STREAM_CHECK(r.str() == "Corsair Dominator Platinum RGB DDR5" && r.str() == "Corsair");
    r.str(); // description
    r.str(); // firmware
    r.str(); // serial
    string location = r.str();
    WORD modes = r.count();
    DWORD selected = r.word();
    LCR_STREAM_CHECK(modes && (!active || selected == 0));
    for (int i = 0; i < modes; ++i)
    {
        string name = r.str();
        r.word(); // mode value
        DWORD flags = r.word();
        r.take(6 * sizeof(DWORD)); // speed and color limits, speed, direction
        DWORD colors = r.word();
        if (!i)
            LCR_STREAM_CHECK(name == "Direct" && flags == 32 && colors == 1);
        r.take(r.count() * sizeof(DWORD));
    }
    LCR_STREAM_CHECK(r.count() == 1);
    r.str();
    LCR_STREAM_CHECK(r.word() == 1 && r.word() == 12 && r.word() == 12 && r.word() == 12 && r.count() == 0);
    LCR_STREAM_CHECK(r.count() == 12);
    for (int i = 0; i < 12; ++i)
    {
        r.str();
        r.word();
    }
    LCR_STREAM_CHECK(r.count() == 12);
    r.take(12 * sizeof(DWORD));
    LCR_STREAM_CHECK(r.pos == data.size());
    return location;
}

struct Header
{
    char magic[4] = {'O', 'R', 'G', 'B'};
    DWORD device, id, size;
};
static_assert(sizeof(Header) == 16);
struct Client
{
    SOCKET fd;
    HANDLE stop;
    void transfer(void *buffer, int bytes, bool sending)
    {
        auto p = static_cast<char *>(buffer);
        while (bytes)
        {
            pauseFor(stop, 0);
            int n = sending ? send(fd, p, bytes, 0) : recv(fd, p, bytes, 0);
            LCR_STREAM_CHECK(n > 0);
            p += n;
            bytes -= n;
        }
    }
    void packet(DWORD device, DWORD id, void *payload = nullptr, DWORD bytes = 0)
    {
        Header h{};
        h.device = device;
        h.id = id;
        h.size = bytes;
        transfer(&h, sizeof h, true);
        transfer(payload, int(bytes), true);
    }
    vector<BYTE> request(DWORD device, DWORD id)
    {
        DWORD version = 1;
        packet(device, id, &version, id ? sizeof version : 0);
        Header h{};
        transfer(&h, sizeof h, false);
        LCR_STREAM_CHECK(!memcmp(h.magic, "ORGB", 4) && h.device == device && h.id == id && h.size <= 65536);
        vector<BYTE> body(h.size);
        transfer(body.data(), int(h.size), false);
        return body;
    }
    DWORD scalar(DWORD id)
    {
        auto body = request(0, id);
        LCR_STREAM_CHECK(body.size() == 4);
        return Reader{body}.word();
    }
    void run(const Lighting &light, HANDLE ready)
    {
        DWORD timeout = 1500;
        BOOL yes = TRUE;
        LCR_STREAM_CHECK(!setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (char *)&timeout, sizeof timeout) &&
              !setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, (char *)&timeout, sizeof timeout) &&
              !setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (char *)&yes, sizeof yes));
        LCR_STREAM_CHECK(scalar(40) >= 1 && scalar(0) == 2);
        string locations[2];
        for (DWORD i = 0; i < 2; ++i)
            locations[i] = validate(request(i, 1), false);
        LCR_STREAM_CHECK(!locations[0].empty() && !locations[1].empty() && locations[0] != locations[1]);
        for (DWORD i = 0; i < 2; ++i)
        {
            packet(i, 1100); // SetCustomMode chooses Direct first
            LCR_STREAM_CHECK(validate(request(i, 1), true) == locations[i]);
        }
        using Clock = chrono::steady_clock;
        auto start = Clock::now();
        for (;;)
        {
            // Protocol 1 sends no frame ACKs. Any unsolicited packet (including
            // device list changes), EOF, or socket error invalidates the indices.
            fd_set reads;
            FD_ZERO(&reads);
            FD_SET(fd, &reads);
            timeval now{};
            LCR_STREAM_CHECK(select(0, &reads, nullptr, nullptr, &now) == 0);
            double seconds = chrono::duration<double>(Clock::now() - start).count();
            for (int i = 0; i < 2; ++i)
            {
                BYTE frame[54] = {54, 0, 0, 0, 12, 0};
                for (int led = 0; led < 12; ++led)
                {
                    DWORD rgb = animationColor(light, i, led, seconds);
                    frame[6 + led * 4] = BYTE(rgb >> 16);
                    frame[7 + led * 4] = BYTE(rgb >> 8);
                    frame[8 + led * 4] = BYTE(rgb);
                }
                packet(i, 1050, frame, sizeof frame);
            }
            if (ready)
            {
                LCR_STREAM_CHECK(SetEvent(ready) != FALSE);
                ready = nullptr;
            }
            pauseFor(stop, 45);
        }
    }
};
} // namespace ramstream

DWORD managedServerPid()
{
    HANDLE job = OpenJobObjectW(JOB_OBJECT_QUERY, FALSE, ramstream::jobName);
    if (!job)
        return 0;
    // Windows may add a console host to this job. Only report the server.
    struct Members
    {
        DWORD assigned, count;
        ULONG_PTR ids[8];
    } members{};
    BOOL ok = QueryInformationJobObject(job, JobObjectBasicProcessIdList, &members, sizeof members, nullptr);
    CloseHandle(job);
    if (!ok)
        return 0;
    DWORD found = 0;
    for (DWORD i = 0; i < members.count; ++i)
    {
        DWORD pid = DWORD(members.ids[i]);
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!process)
            continue;
        wchar_t path[MAX_PATH]{};
        DWORD size = MAX_PATH;
        BOOL known = QueryFullProcessImageNameW(process, 0, path, &size);
        CloseHandle(process);
        auto slash = known ? wcsrchr(path, L'\\') : nullptr;
#ifdef LCR_STREAM_TEST
        constexpr auto name = L"stream_test.exe";
#else
        constexpr auto name = L"OpenRGB.exe";
#endif
        if (slash && !_wcsicmp(slash + 1, name))
        {
            if (found)
                return 0;
            found = pid;
        }
    }
    return found;
}
int streamRam(const Lighting &light, HANDLE stop, HANDLE ready)
{
    using namespace ramstream;
    failureLine = 0;
    try
    {
        LCR_STREAM_CHECK(stop && ready);
        pauseFor(stop, 0);

        Winsock network;
        auto dir = fs::temp_directory_path() / (L"LCR-stream-" + to_wstring(GetCurrentProcessId()) +
                                                 L"-" + to_wstring(GetTickCount64()));
        LCR_STREAM_CHECK(fs::create_directory(dir));
        Temp cleanup{dir};
        ofstream file(dir / L"OpenRGB.json");
        file << config(2);
        file.close();
        LCR_STREAM_CHECK(bool(file));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        int len = sizeof addr;
        {
            Socket probe;
            LCR_STREAM_CHECK(!bind(probe.fd, (sockaddr *)&addr, len) && !getsockname(probe.fd, (sockaddr *)&addr, &len));
        }
        Server server;
        server.start(dir, ntohs(addr.sin_port));
        auto deadline = GetTickCount64() + 16000;
        while (!detectionComplete(dir) || !ownsPort(server.pid, addr.sin_port))
        {
            LCR_STREAM_CHECK(WaitForSingleObject(server.process, 0) == WAIT_TIMEOUT && GetTickCount64() < deadline);
            pauseFor(stop, 100);
        }
        Socket client;
        sockaddr_in local{};
        LCR_STREAM_CHECK(!connect(client.fd, (sockaddr *)&addr, sizeof addr) &&
              !getsockname(client.fd, (sockaddr *)&local, &len));
        LCR_STREAM_CHECK(ownsPort(server.pid, addr.sin_port, local.sin_port) &&
              WaitForSingleObject(server.process, 0) == WAIT_TIMEOUT);
        Client{client.fd, stop}.run(light, ready);
    }
    catch (const Stopped &) { return 0; }
    catch (...) { return stop && WaitForSingleObject(stop, 0) == WAIT_OBJECT_0 ? 0 : 4; }
    return 4;
}


#undef LCR_STREAM_CHECK
