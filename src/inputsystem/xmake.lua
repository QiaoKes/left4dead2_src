target("inputsystem")
    set_kind("shared")
    add_defines("DLLNAME=inputsystem", "MEMOVERRIDE_MODULE=inputsystem", "_USRDLL")
    add_deps("tier0", "tier1", "tier2", "mathlib", "vstdlib")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32", "winmm", "rpcrt4",
                 "ws2_32")
    add_files("inputsystem.cpp", "joystick.cpp", "key_translation.cpp", "xcontroller.cpp")
target_end()
