#pragma once
#include "tier0/perf_trace.h"

// Listen-server diagnostics. Only the host thread owns these marks.
#if defined(_WIN32) && !defined(_X360) && !defined(DEDICATED)
namespace PerfDetail
{
enum Stage { Begin, Setup, View, Swap, Finish, End, Count };
extern int phase;
void Mark(Stage stage);
}
#define PERF_SCREEN_MARK(stage) do { if (PerfDetail::phase || (PerfTrace::Enabled() && PerfTrace::PlayEnabled())) PerfDetail::Mark(PerfDetail::stage); } while (0)
#else
#define PERF_SCREEN_MARK(stage) ((void)0)
#endif
