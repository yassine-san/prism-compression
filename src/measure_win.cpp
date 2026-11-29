#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <string>
#include <vector>

static std::wstring quote(const wchar_t *s) {
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (; *s; ++s) {
        if (*s == L'\\') {
            ++slashes;
            continue;
        }
        if (*s == L'"') {
            out.append(slashes * 2 + 1, L'\\');
            out += L'"';
        } else {
            out.append(slashes, L'\\');
            out += *s;
        }
        slashes = 0;
    }
    out.append(slashes * 2, L'\\');
    out += L'"';
    return out;
}
static double seconds(FILETIME t) {
    ULARGE_INTEGER n;
    n.LowPart = t.dwLowDateTime;
    n.HighPart = t.dwHighDateTime;
    return double(n.QuadPart) / 10000000.0;
}
static int error(const char *operation, DWORD code) {
    std::fprintf(stderr, "measure_win: %s failed (Windows error %lu)\n", operation,
                 (unsigned long)code);
    return 2;
}
int wmain(int argc, wchar_t **argv) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: measure_win.exe program.exe [arguments...]\n");
        return 2;
    }
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (!job)
        return error("CreateJobObjectW", GetLastError());
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits))) {
        DWORD e = GetLastError();
        CloseHandle(job);
        return error("SetInformationJobObject", e);
    }
    std::wstring cmd;
    for (int i = 1; i < argc; ++i) {
        if (i > 1)
            cmd += L' ';
        cmd += quote(argv[i]);
    }
    std::vector<wchar_t> mutableCmd(cmd.begin(), cmd.end());
    mutableCmd.push_back(0);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    LARGE_INTEGER freq, start, end;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    if (!CreateProcessW(argv[1], mutableCmd.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED,
                        nullptr, nullptr, &si, &pi)) {
        DWORD e = GetLastError();
        CloseHandle(job);
        return error("CreateProcessW", e);
    }
    if (!AssignProcessToJobObject(job, pi.hProcess)) {
        DWORD e = GetLastError();
        TerminateProcess(pi.hProcess, 2);
        WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        CloseHandle(job);
        return error("AssignProcessToJobObject", e);
    }
    if (ResumeThread(pi.hThread) == DWORD(-1)) {
        DWORD e = GetLastError();
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        CloseHandle(job);
        return error("ResumeThread", e);
    }
    CloseHandle(pi.hThread);
    if (WaitForSingleObject(pi.hProcess, INFINITE) != WAIT_OBJECT_0) {
        DWORD e = GetLastError();
        CloseHandle(pi.hProcess);
        CloseHandle(job);
        return error("WaitForSingleObject", e);
    }
    QueryPerformanceCounter(&end);
    DWORD exitCode;
    FILETIME created, exited, kernel, user;
    bool timesOk = GetProcessTimes(pi.hProcess, &created, &exited, &kernel, &user) != 0;
    bool exitOk = GetExitCodeProcess(pi.hProcess, &exitCode) != 0;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
    bool memoryOk = QueryInformationJobObject(job, JobObjectExtendedLimitInformation, &info,
                                              sizeof(info), nullptr) != 0;
    CloseHandle(pi.hProcess);
    CloseHandle(job);
    if (!timesOk || !exitOk || !memoryOk)
        return error("process accounting", ERROR_INVALID_DATA);
    double wall = double(end.QuadPart - start.QuadPart) / double(freq.QuadPart);
    double us = seconds(user), ks = seconds(kernel);
    // The OS retains the job's peak process committed memory after process exit.
    // Do not silently present an unavailable/zero counter as a measured zero peak.
    std::printf("{\"ExitCode\":%lu,\"WallSeconds\":%.9f,\"UserSeconds\":%.9f,\"KernelSeconds\":%."
                "9f,\"CpuSeconds\":%.9f,\"CpuPercentOneCore\":%.6f,\"PeakCommitBytes\":",
                (unsigned long)exitCode, wall, us, ks, us + ks,
                wall > 0 ? 100 * (us + ks) / wall : 0);
    if (info.PeakProcessMemoryUsed)
        std::printf("%llu", (unsigned long long)info.PeakProcessMemoryUsed);
    else
        std::printf("null");
    std::printf("}\n");
    return 0;
}
