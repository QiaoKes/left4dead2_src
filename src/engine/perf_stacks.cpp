// Windows x64, isolated perf_detail runs only. Resolve symbols after the game exits.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>

namespace {
struct Module {
    DWORD64 base, end;
    RUNTIME_FUNCTION *table;
    DWORD entries;
    char name[MAX_PATH];
};
struct Sample {
    LARGE_INTEGER qpc;
    DWORD tid, count;
    ULONG64 cycles, pc[48];
};
struct Thread {
    HANDLE handle;
    DWORD id;
    ULONG64 last;
};
Module images[512];
DWORD imageCount, mainId, used, failed;
Sample *samples;
constexpr DWORD capacity = 160000;
HANDLE quit, worker;

// Use the startup snapshot of static x64 unwind tables. Never enter the
// loader, heap, symbol handler or game code while another thread is stopped.
void Unwind(CONTEXT &ctx, Sample &s)
{
    __try {
        while (ctx.Rip && s.count < 48) {
            DWORD64 pc = ctx.Rip - (s.count ? 1 : 0);
            s.pc[s.count++] = pc;
            Module *image = nullptr;
            for (DWORD i = 0; i < imageCount; ++i)
                if (pc >= images[i].base && pc < images[i].end) { image = &images[i]; break; }
            if (!image) return;
            DWORD lo = 0, hi = image->entries;
            while (lo < hi) {
                DWORD mid = (lo + hi) / 2;
                if (image->table[mid].EndAddress <= pc - image->base) lo = mid + 1;
                else hi = mid;
            }
            DWORD64 old = ctx.Rsp;
            if (lo < image->entries && image->table[lo].BeginAddress <= pc - image->base) {
                PVOID data;
                DWORD64 frame;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, image->base, pc, image->table + lo,
                                 &ctx, &data, &frame, nullptr);
            } else {
                ctx.Rip = *reinterpret_cast<DWORD64 *>(ctx.Rsp);
                ctx.Rsp += 8;
            }
            if (ctx.Rsp <= old) break;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) { ++failed; }
}

DWORD WINAPI Collect(void *)
{
    Thread threads[512]{};
    DWORD count = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return 1;
    THREADENTRY32 e{sizeof(e)};
    for (BOOL ok = Thread32First(snap, &e); ok && count < 512; ok = Thread32Next(snap, &e)) {
        if (e.th32OwnerProcessID != GetCurrentProcessId() || e.th32ThreadID == GetCurrentThreadId()) continue;
        HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION,
                              FALSE, e.th32ThreadID);
        if (h && GetProcessIdOfThread(h) == GetCurrentProcessId()) {
            threads[count++] = {h, e.th32ThreadID, 0};
        } else if (h) CloseHandle(h);
    }
    CloseHandle(snap);
    while (used < capacity && WaitForSingleObject(quit, 1) == WAIT_TIMEOUT) {
        for (DWORD i = 0; i < count && used < capacity; ++i) {
            auto &t = threads[i];
            ULONG64 now;
            if (!QueryThreadCycleTime(t.handle, &now)) continue;
            ULONG64 delta = now - t.last;
            t.last = now;
            if (delta < 50000 || delta == now) continue;
            Sample &s = samples[used];
            CONTEXT ctx{};
            ctx.ContextFlags = CONTEXT_FULL;
            if (SuspendThread(t.handle) == DWORD(-1)) { ++failed; continue; }
            QueryPerformanceCounter(&s.qpc);
            if (GetThreadContext(t.handle, &ctx)) Unwind(ctx, s);
            ResumeThread(t.handle);
            if (s.count) { s.tid = t.id; s.cycles = delta; ++used; }
            else ++failed;
        }
    }
    for (DWORD i = 0; i < count; ++i) CloseHandle(threads[i].handle);
    return 0;
}
}

void PerfStacksPhase(int phase)
{
    if (phase == 1 && !worker) {
        mainId = GetCurrentThreadId();
        used = failed = imageCount = 0;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
        if (snap == INVALID_HANDLE_VALUE) return;
        MODULEENTRY32W e{sizeof(e)};
        for (BOOL ok = Module32FirstW(snap, &e); ok && imageCount < 512; ok = Module32NextW(snap, &e)) {
            auto &m = images[imageCount++];
            m.base = reinterpret_cast<DWORD64>(e.modBaseAddr);
            m.end = m.base + e.modBaseSize;
            WideCharToMultiByte(CP_UTF8, 0, e.szModule, -1, m.name, MAX_PATH, nullptr, nullptr);
            auto dos = reinterpret_cast<IMAGE_DOS_HEADER *>(m.base);
            auto nt = reinterpret_cast<IMAGE_NT_HEADERS64 *>(m.base + dos->e_lfanew);
            auto dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
            m.table = reinterpret_cast<RUNTIME_FUNCTION *>(m.base + dir.VirtualAddress);
            m.entries = dir.Size / sizeof(RUNTIME_FUNCTION);
        }
        CloseHandle(snap);
        samples = static_cast<Sample *>(VirtualAlloc(nullptr, capacity * sizeof(Sample), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!samples) return;
        quit = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (quit) worker = CreateThread(nullptr, 0, Collect, nullptr, 0, nullptr);
        if (worker) return;
    } else if (!phase && worker) {
        SetEvent(quit);
        WaitForSingleObject(worker, INFINITE);
        CloseHandle(worker);
        worker = nullptr;
        char path[80];
        sprintf_s(path, "perf_stacks_%lu.csv", GetCurrentProcessId());
        FILE *f = nullptr;
        if (!fopen_s(&f, path, "wx")) {
            fprintf(f, "main,%lu,%lu,%lu\n", mainId, used, failed);
            for (DWORD i = 0; i < imageCount; ++i)
                fprintf(f, "image,%llu,%llu,%s\n", images[i].base, images[i].end, images[i].name);
            for (DWORD i = 0; i < used; ++i) {
                auto &s = samples[i];
                fprintf(f, "%lld,%lu,%llu", s.qpc.QuadPart, s.tid, s.cycles);
                for (DWORD j = 0; j < s.count; ++j) fprintf(f, ",%llu", s.pc[j]);
                fprintf(f, "\n");
            }
            fclose(f);
        }
    } else return;
    if (quit) CloseHandle(quit);
    VirtualFree(samples, 0, MEM_RELEASE);
}
