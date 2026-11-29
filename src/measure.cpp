// Linux benchmark launcher: child-specific wait4 resource accounting.
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#include <chrono>
#include <cstdio>
int main(int argc, char **argv) {
    if (argc < 2)
        return 2;
    auto begin = std::chrono::steady_clock::now();
    pid_t pid = fork();
    if (pid < 0)
        return 2;
    if (!pid) {
        execv(argv[1], argv + 1);
        _exit(127);
    }
    int status = 0;
    rusage u{};
    if (wait4(pid, &status, 0, &u) < 0)
        return 2;
    double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    if (!WIFEXITED(status) || WEXITSTATUS(status))
        return 1;
    double user = u.ru_utime.tv_sec + u.ru_utime.tv_usec / 1e6,
           sys = u.ru_stime.tv_sec + u.ru_stime.tv_usec / 1e6;
    printf("{\"wall_s\":%.9f,\"user_s\":%.9f,\"system_s\":%.9f,\"cpu_pct\":%.6f,\"peak_rss_kib\":%"
           "ld}\n",
           wall, user, sys, 100 * (user + sys) / wall, u.ru_maxrss);
}
