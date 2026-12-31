// Talks to the installed helper like the app does: one program, first without a password window, then with one.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <systemd/sd-bus.h>
#include <unistd.h>
static const char *N = "io.github.jithendiran.Argussweep.Helper1", *P = "/io/github/jithendiran/Argussweep/Helper1";
static sd_bus* bus;
// Calls the helper and prints how it ended. `ask`: a password window is allowed.
static sd_bus_message* call(const char* method, bool ask, unsigned pid = 0, unsigned long long start = 0, const char* a = nullptr, const char* b = nullptr) {
    sd_bus_message *m = nullptr, *reply = nullptr; sd_bus_error e = SD_BUS_ERROR_NULL;
    sd_bus_message_new_method_call(bus, &m, N, P, N, method);
    sd_bus_message_set_allow_interactive_authorization(m, ask);
    if (pid) sd_bus_message_append(m, "ut", pid, start);
    if (a && !b) sd_bus_message_append(m, "s", a);
    if (b) sd_bus_message_append(m, "ss", a, b);
    const int r = sd_bus_call(bus, m, 60'000'000, &e, &reply);
    printf("RESULT %-16s %-9s %s\n", method, ask ? "may-ask" : "no-window", r < 0 ? e.name : "ok"); fflush(stdout);
    sd_bus_error_free(&e); sd_bus_message_unref(m);
    return r < 0 ? nullptr : reply;
}

// Counts the processes, and how many of root's still hide something.
static void processes(sd_bus_message* m) {
    if (!m) return;
    static const char* const kFields = "utuusssuidtddduttttudda(sddu)";
    int all = 0, hidden = 0;
    sd_bus_message_enter_container(m, 'a', "(utuusssuidtddduttttudda(sddu))");
    unsigned pid, parent, user, threads, flags; unsigned long long start, memory; const char *name, *app, *state; int nice; double cpu, rd, wr, gpu, in, out; unsigned long long swap, readTotal, writeTotal, gpuMemory; unsigned connections; int measured = 0, filing = 0, reading = 0, refused = 0;
    while (sd_bus_message_enter_container(m, 'r', kFields) > 0) {
        sd_bus_message_read(m, "utuusssuidtddduttttudd", &pid, &start, &parent, &user, &name, &app, &state, &threads, &nice, &cpu, &memory, &rd, &wr, &gpu, &flags,
                            &swap, &readTotal, &writeTotal, &gpuMemory, &connections, &in, &out);
        const char* device; double first, second; unsigned count; bool drive = false, ram = false;
        sd_bus_message_enter_container(m, 'a', "(sddu)");
        while (sd_bus_message_read(m, "(sddu)", &device, &first, &second, &count) > 0) { drive = drive || strncmp(device, "volume:", 7) == 0; ram = ram || !strcmp(device, "memory"); }
        sd_bus_message_exit_container(m); sd_bus_message_exit_container(m);
        ++all; if ((flags & 4) || (flags & 8)) ++hidden; if (user == 0 && (flags & 128)) ++measured; if (user == 0 && drive) ++filing; if (user == 0 && ram) ++reading; if (flags & 512) ++refused; }
    printf("RESULT   %d processes, %d still hidden, %d of root's use the network\n", all, hidden, measured);
    printf("RESULT   %d of root's have a file open on a drive\n", filing);
    printf("RESULT   %d of root's have their reads from RAM counted, %d refused\n", reading, refused);
}

// Counts the devices of each kind.
static void devices(sd_bus_message* m) {
    if (!m) return;
    std::map<std::string, int> kinds; const char *id, *kind, *parent, *name; std::string first;
    sd_bus_message_enter_container(m, 'a', "(ssssa(syv))");
    while (sd_bus_message_enter_container(m, 'r', "ssssa(syv)") > 0) {
        sd_bus_message_read(m, "ssss", &id, &kind, &parent, &name); if (!kinds[kind]++) first += std::string(" [") + name + "]";
        sd_bus_message_skip(m, "a(syv)"); sd_bus_message_exit_container(m); }
    for (auto& [k, n] : kinds) printf("RESULT   %d x %s\n", n, k.c_str());
    printf("RESULT   first:%s\n", first.c_str());
}

// Counts the rows of a list.
static void rows(const char* list, sd_bus_message* m) {
    if (!m) return;
    int n = 0; sd_bus_message_skip(m, "as"); sd_bus_message_enter_container(m, 'a', "as");
    while (sd_bus_message_skip(m, "as") > 0 && !sd_bus_message_at_end(m, 0)) ++n;
    printf("RESULT   %s of root's program: %d rows\n", list, n + 1);
}

// When a process started, in clock ticks: with its ID it names the process.
static unsigned long long startOf(unsigned pid) {
    FILE* f = fopen(("/proc/" + std::to_string(pid) + "/stat").c_str(), "r"); char b[2048] = {}; if (!f) return 0; (void)!fread(b, 1, 2047, f); fclose(f);
    char* p = strrchr(b, ')') + 2; for (int i = 3; i < 22; ++i) p = strchr(p, ' ') + 1; return strtoull(p, nullptr, 10);
}
int main(int argc, char** argv) {
    if (argc == 2 && !strcmp(argv[1], "stranger")) {  // another program of the same person, while the first is unlocked
        sd_bus_open_system(&bus); printf("RESULT stranger:\n"); call("GetProcesses", false); call("GetHardware", false); call("GetKernelMemory", false); call("GetProcessesWithMemoryReads", false); return 0; }
    const unsigned victim = argc > 1 ? atoi(argv[1]) : 0;
    sd_bus_open_system(&bus); sleep(3);  // the password agent registers
    call("GetProcesses", false); call("GetKernelMemory", false); call("GetProcessesWithMemoryReads", false);
    call("Unlock", true);
    call("GetProcesses", false); sleep(1); processes(call("GetProcesses", false));
    call("GetProcessesWithMemoryReads", false); sleep(1); processes(call("GetProcessesWithMemoryReads", false));
    devices(call("GetKernelMemory", false)); devices(call("GetHardware", false));
    call("GetProcessDetails", false, victim, startOf(victim));
    if (system("/opt/t/client stranger")) puts("RESULT stranger did not run");
    for (const char* list : {"files", "environment", "threads", "limits"}) rows(list, call("GetProcessList", false, victim, startOf(victim), list));
    call("GetProcessList", false, victim, startOf(victim), "nonsense");
    call("ControlProcess", false, victim, startOf(victim), "force-quit", "");
    call("ControlProcess", true, victim, startOf(victim), "force-quit", "");
    sleep(1); printf("RESULT root's program is %s\n", access(("/proc/" + std::to_string(victim)).c_str(), F_OK) ? "gone" : "still there");
}
