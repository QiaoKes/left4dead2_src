target("tier0")
    add_rules("perf.symbols")
    set_kind("shared")
    add_defines("TIER0_DLL_EXPORT")
    add_includedirs(".")
    add_syslinks("ws2_32", "winmm", "user32", "advapi32")
    add_files("assert_dialog.rc")
    -- Select exception handling per file. Only minidump catches SEH exceptions.
    set_exceptions("none")
    add_files("assert_dialog.cpp", "commandline.cpp",
              "cpu.cpp", "cputopology.cpp", "dbg.cpp", "dynfunction.cpp",
              "etwprof.cpp", "fasttimer.cpp", "logging.cpp", "mem.cpp",
              "mem_helpers.cpp", "memdbg.cpp", "memstd.cpp", "memvalidate.cpp",
              "miniprofiler.cpp", "pch_tier0.cpp", "platform_independent.cpp",
              "platform.cpp", "perf_events.cpp", "platwindow.cpp", "progressbar.cpp", "security.cpp",
              "stacktools.cpp", "systeminformation.cpp", "thread.cpp",
              "threadtools.cpp", "tier0_strtools.cpp", "tslist.cpp", "vcrmode.cpp",
              "vprof.cpp", "win32consoleio.cpp", {cxxflags = "/EHsc"})
    -- The old Pentium 4 profiler uses 32-bit inline assembly.
    add_files("pme_posix.cpp", {cxxflags = "/EHsc"})
    add_files("minidump.cpp", {cxxflags = "/EHa"})
