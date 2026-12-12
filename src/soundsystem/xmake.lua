target("soundsystem")
    set_kind("shared")
    add_defines("DLLNAME=soundsystem", "MEMOVERRIDE_MODULE=soundsystem", "SOUNDSYSTEM_EXPORTS",
                "_USRDLL")
    add_deps("tier0", "tier1", "tier2", "mathlib", "vstdlib")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32", "dsound", "dxguid",
                 "winmm", "rpcrt4", "ws2_32")
    add_files("../public/sentence.cpp", "../public/phonemeconverter.cpp", "snd_audio_source.cpp",
              "snd_dev_wave.cpp", "snd_io.cpp", "snd_wave_mixer.cpp", "snd_wave_mixer_adpcm.cpp",
              "snd_wave_source.cpp", "soundsystem.cpp")
target_end()
