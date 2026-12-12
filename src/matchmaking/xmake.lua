target("matchmaking")
    set_kind("shared")
    add_defines("CSTRIKE_DLL", "DLLNAME=matchmaking", "MATCHMAKING_DLL",
                "MEMOVERRIDE_MODULE=matchmaking", "NO_STRING_T", "PROTECTED_THINGS_ENABLE", "TERROR",
                "VECTOR", "VERSION_SAFE_STEAM_API_INTERFACES", "_USRDLL")
    add_deps("tier0", "tier1", "tier2", "tier3", "mathlib", "vstdlib", "gcsdk")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32", "ws2_32", "wininet",
                 "rpcrt4")
    add_includedirs(".", "../gcsdk/steamextra", "../game/shared", "../common/xlast_left4dead2")
    add_linkdirs("../lib/win64/lib")
    add_links("steam_api64")
    add_files("ds_searcher.cpp", "leaderboards.cpp", "match_searcher.cpp", "mm_session.cpp",
              "mm_session_offline_custom.cpp", "mm_session_online_client.cpp",
              "mm_session_online_host.cpp", "mm_session_online_search.cpp",
              "mm_session_online_teamsearch.cpp", "player.cpp", "searchmanager.cpp", "sys_session.cpp",
              "datacenter.cpp", "extkeyvalues.cpp", "main.cpp", "matchmakingqos.cpp", "matchsystem.cpp",
              "mm_events.cpp", "mm_extensions.cpp", "mm_framework.cpp", "mm_netmgr.cpp",
              "mm_netmsgcontroller.cpp", "mm_voice.cpp", "playermanager.cpp", "servermanager.cpp",
              "steam_apihook.cpp", "steam_datacenterjobs.cpp", "steam_lobbyapi.cpp",
              "x360_lobbyapi.cpp", "x360_netmgr.cpp",
              "x360_xlsp_cmd.cpp", "../public/filesystem_helpers.cpp", "left4dead2/matchext_l4d.cpp",
              "left4dead2/mm_title.cpp", "left4dead2/mm_title_gamesettingsmgr.cpp",
              "left4dead2/mm_title_main.cpp", "left4dead2/mm_title_richpresence.cpp",
              "left4dead2/mm_title_titledata.cpp")
target_end()
