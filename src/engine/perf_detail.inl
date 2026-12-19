// QPC is shared with PresentMon. Cycles are not elapsed CPU time.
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
int phase = 0;
static Stamp stamps[Count];
static LARGE_INTEGER beginQpc;

static void BeginFrame()
{
    for ( auto &stamp : stamps ) stamp = {};
    QueryPerformanceCounter(&beginQpc);
}

// Screen boundaries stay with their producer even with asynchronous replay.
static void RecordFrame(float client, float server, float render, float join,
                        float input, float cldll, float sound, float exec)
{
    static const auto frequency = [] {
        LARGE_INTEGER value;
        QueryPerformanceFrequency(&value);
        return value.QuadPart;
    }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if ( PerfTrace::PlayEnabled() )
    {
        auto &local = GetBaseLocalClient();
        const bool active = local.IsActive();
        const auto window = static_cast<HWND>( game->GetMainWindow() );
        const bool focus = game->IsActiveApp() && window && GetForegroundWindow() == window && !IsIconic( window );
        auto &sample = PerfTrace::Context();
        const bool haveView = active && sample.viewFrame == host_framecount;
        if ( !active || !sv.IsActive() ) sample.sampleTick = sample.infected = sample.attackers = -1;
        char level[sizeof local.m_szLevelNameShort];
        Q_strncpy( level, local.m_szLevelNameShort[0] ? local.m_szLevelNameShort : "-", sizeof level );
        for ( char &ch : level )
        {
            if ( !ch ) break;
            if ( static_cast<unsigned char>(ch) <= ' ' || ch == '=' ) ch = '_';
        }
#ifdef L4D2_CLIENT_TRACE
        static LONGLONG lastMarker = 0;
        if ( PerfTrace::Enabled() && ( !lastMarker || now.QuadPart - lastMarker >= frequency ) )
        {
            char marker[48];
            Q_snprintf( marker, sizeof marker, "Play.Frame.%u", unsigned( host_framecount ) );
            TracyCMessage( marker, Q_strlen( marker ) );
            lastMarker = now.QuadPart;
        }
#endif
        PerfTrace::Emit( "PERF_PLAY frame=%u tick=%d begin=%lld end=%lld map=%s "
            "active=%d menu=%d loading=%d paused=%d focus=%d flashlight=%d queue=%d "
            "view=%d x=%.2f y=%.2f z=%.2f pitch=%.2f yaw=%.2f infected=%d infected_tick=%d "
            "attackers=%d combat=%d threaded=%d frame_ms=%.4f sim_ms=%.4f client_ms=%.4f render_ms=%.4f wait_ms=%.4f "
            "cldll_ms=%.4f input_ms=%.4f sound_ms=%.4f",
            unsigned( host_framecount ), host_tickcount, beginQpc.QuadPart, now.QuadPart, level,
            int( active ), int( EngineVGui()->IsGameUIVisible() ), int( scr_drawloading != 0 ),
            int( local.IsPaused() ), int( focus ), haveView ? sample.flashlight : -1,
            g_pMaterialSystem ? int( g_pMaterialSystem->GetThreadMode() ) : -1,
            int( haveView ), haveView ? sample.x : 0, haveView ? sample.y : 0, haveView ? sample.z : 0,
            haveView ? sample.pitch : 0, haveView ? sample.yaw : 0, sample.infected, sample.sampleTick,
            sample.attackers, sample.attackers < 0 ? -1 : int( sample.attackers > 0 ),
            int( IsEngineThreaded() ), 1000.0 * (now.QuadPart - beginQpc.QuadPart) / frequency,
            server, client, render, join, cldll, input, sound );
        if ( !PerfTrace::Enabled() ) return;
    }
    CLIENT_TRACE_PLOT("Host.FrameID", host_framecount);
    CLIENT_TRACE_PLOT("Host.Tick", host_tickcount);
    PerfTrace::Emit("PERF_CPU frame=%u tick=%d qpc=%lld begin_qpc=%lld frequency=%lld phase=%d "
        "client_ms=%.5f server_ms=%.5f render_ms=%.5f join_ms=%.5f cldll_ms=%.5f "
        "sound_ms=%.5f input_ms=%.5f exec_ms=%.5f "
        "screen_begin_qpc=%lld begin_cycles=%llu setup_qpc=%lld setup_cycles=%llu "
        "view_qpc=%lld view_cycles=%llu swap_qpc=%lld swap_cycles=%llu "
        "finish_qpc=%lld finish_cycles=%llu end_qpc=%lld end_cycles=%llu",
        unsigned(host_framecount), host_tickcount, now.QuadPart, beginQpc.QuadPart, frequency, phase,
        client, server, render, join, cldll, sound, input, exec,
        stamps[Begin].qpc.QuadPart, stamps[Begin].cycles, stamps[Setup].qpc.QuadPart, stamps[Setup].cycles,
        stamps[View].qpc.QuadPart, stamps[View].cycles, stamps[Swap].qpc.QuadPart, stamps[Swap].cycles,
        stamps[Finish].qpc.QuadPart, stamps[Finish].cycles, stamps[End].qpc.QuadPart, stamps[End].cycles);
}

void Mark(Stage stage)
{
    auto &stamp = stamps[stage];
    QueryPerformanceCounter(&stamp.qpc);
    if (!QueryThreadCycleTime(GetCurrentThread(), &stamp.cycles)) stamp.cycles = 0;
}

}

CON_COMMAND_F(perf_detail_phase, "Local performance scenario phase", FCVAR_RELEASE | FCVAR_DONTRECORD)
{
    if (PerfTrace::PlayEnabled() || !PerfTrace::Enabled() || args.ArgC() != 2 || !ThreadInMainThread()) return;
    using namespace PerfDetail;
    int next = atoi(args[1]);
    if (!((phase == 0 && next == 1) || (phase == 1 && next == 2) || (phase == 2 && next == 0))) return;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    phase = next;
    if (phase == 1) { CLIENT_TRACE_MESSAGE("Probe.Before"); }
    if (phase == 2) { CLIENT_TRACE_MESSAGE("Probe.Horde"); }
    if (phase == 0) { CLIENT_TRACE_MESSAGE("Probe.End"); }
    PerfTrace::Emit("PERF_PHASE phase=%d qpc=%lld frame=%d tick=%d\n", phase, now.QuadPart, host_framecount, host_tickcount);
#ifdef L4D2_PERF_STACKS
    if (CommandLine()->FindParm("-perfstacks")) PerfStacksPhase(phase);
#endif
}
