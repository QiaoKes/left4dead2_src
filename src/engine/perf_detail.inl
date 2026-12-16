// Included by host.cpp in desktop client builds. Defer output until after
// PERF_END. QPC is shared with PresentMon. Cycles are not elapsed CPU time.
#ifdef L4D2_PERF_STACKS
void PerfStacksPhase(int phase);
#endif
namespace PerfDetail
{
struct Stamp
{
    LARGE_INTEGER qpc;
    ULONG64 cycles;
};
struct Row
{
    Stamp stamps[Count];
    LARGE_INTEGER qpc;
    int phase, frame, tick;
    float client, server, render, join, input, cldll, sound;
};
int phase = 0;
static Row current{};
static CUtlVector<Row> rows;

void Mark(Stage stage)
{
    auto &stamp = current.stamps[stage];
    QueryPerformanceCounter(&stamp.qpc);
    if (!QueryThreadCycleTime(GetCurrentThread(), &stamp.cycles)) stamp.cycles = 0;
}

static void Flush()
{
    char path[80];
    V_snprintf(path, sizeof(path), "perf_detail_%lu.csv", GetCurrentProcessId());
    FILE *f = nullptr;
    if (fopen_s(&f, path, "wx") || !f)
    {
        Warning("PERF_DETAIL output unavailable\n");
        return;
    }
    fprintf(f, "phase,frame,tick,qpc,client_ms,server_ms,render_ms,join_ms,input_ms,cldll_ms,sound_ms");
    for (const char *name : {"begin","setup","view","swap","finish","end"})
        fprintf(f, ",%s_qpc,%s_cycles", name, name);
    fprintf(f, "\n");
    for (int i = 0; i < rows.Count(); ++i)
    {
        const Row &r = rows[i];
        fprintf(f, "%d,%d,%d,%lld,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f", r.phase, r.frame, r.tick,
                r.qpc.QuadPart, r.client, r.server, r.render, r.join, r.input, r.cldll, r.sound);
        for (auto &s : r.stamps) fprintf(f, ",%lld,%llu", s.qpc.QuadPart, s.cycles);
        fprintf(f, "\n");
    }
    if (fclose(f)) Warning("PERF_DETAIL write failed\n");
    rows.Purge();
}
}

CON_COMMAND_F(perf_detail_phase, "Local performance scenario phase", FCVAR_RELEASE | FCVAR_DONTRECORD)
{
    auto *cmd = CommandLine();
    if (!cmd->FindParm("-perfdetail") || !cmd->FindParm("-perfmonitor") || !cmd->FindParm("-localbaseline") ||
        !cmd->FindParm("-insecure") || !cmd->FindParm("-testscript") || args.ArgC() != 2 || !ThreadInMainThread()) return;
    using namespace PerfDetail;
    int next = atoi(args[1]);
    if (!((phase == 0 && next == 1) || (phase == 1 && next == 2) || (phase == 2 && next == 0))) return;
    if (next == 1) rows.EnsureCapacity(32768);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    phase = next;
    if (phase == 1) { CLIENT_TRACE_MESSAGE("Probe.Before"); }
    if (phase == 2) { CLIENT_TRACE_MESSAGE("Probe.Horde"); }
    if (phase == 0) { CLIENT_TRACE_MESSAGE("Probe.End"); }
    Msg("PERF_PHASE phase=%d qpc=%lld frame=%d tick=%d\n", phase, now.QuadPart, host_framecount, host_tickcount);
#ifdef L4D2_PERF_STACKS
    if (cmd->FindParm("-perfstacks")) PerfStacksPhase(phase);
#endif
    if (phase == 0) Flush();
}
