target("engine")
    add_files("config_sync.cpp")
    add_rules("client.trace")
    add_rules("perf.symbols")
    set_kind("shared")
    if has_config("perf_symbols") and is_mode("release") then
        add_files("perf_stacks.cpp")
        add_files("host.cpp", {defines = "L4D2_PERF_STACKS"})
    else
        add_files("host.cpp")
    end
    if has_config("perf_background") then
        add_files("sys_engine.cpp", {defines = "L4D2_PERF_BACKGROUND_BUILD=1"})
    else
        add_files("sys_engine.cpp")
    end
    add_defines("BINK_VIDEO", "BUMPMAP", "DLLNAME=engine", "ENGINE_DLL", "L4D2_DEDICATED_CRT",
                "MEMOVERRIDE_MODULE=engine", "PROTECTED_THINGS_ENABLE", "USE_BREAKPAD_HANDLER",
                "USE_CONVARS", "VERSION_SAFE_STEAM_API_INTERFACES", "VOICE_OVER_IP", "_ADD_EAX_",
                "_USRDLL", "__USEA3D")
    add_deps("tier0", "tier1", "tier2", "tier3", "vstdlib", "appframework", "bitmap", "dmxloader",
             "mathlib", "matsys_controls", "videocfg", "vtf", "socketlib", "vgui_controls", "bzip2")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32", "dsound", "dxguid",
                 "dinput8", "winmm", "wsock32", "ws2_32", "wininet", "vfw32", "rpcrt4", "iphlpapi")
    add_includedirs(".", "audio", "audio/private", "audio/public", "../utils/bzip2")
    add_linkdirs("../lib/win64/lib")
    add_links("steam_api64")
    add_includedirs("../lib/win64/include")
    add_packages("libjpeg-turbo")
    add_cxxflags("/FIl4d2_windows_dedicated.h", {force = true})
    add_files("client_pch.cpp", "cl_rcon.cpp", "rpt_engine.cpp", "cl_steamauth.cpp", "clientframe.cpp",
              "decal_clip.cpp", "demofile.cpp", "devshotgenerator.cpp", "occlusionsystem.cpp",
              "tmessage.cpp", "r_efx.cpp", "view.cpp", "baseclient.cpp", "baseclientstate.cpp",
              "cbenchmark.cpp", "cdll_engine_int.cpp", "cl_main.cpp", "cl_demo.cpp", "cl_demoaction.cpp",
              "cl_demoaction_types.cpp", "cl_demoactioneditors.cpp", "cl_demoactionmanager.cpp",
              "cl_demoeditorpanel.cpp", "cl_demosmootherpanel.cpp", "cl_demouipanel.cpp",
              "cl_foguipanel.cpp", "cl_txviewpanel.cpp", "cl_entityreport.cpp", "cl_ents_parse.cpp",
              "cl_localnetworkbackdoor.cpp", "cl_parse_event.cpp", "cl_pluginhelpers.cpp", "cl_pred.cpp",
              "cl_splitscreen.cpp", "cl_texturelistpanel.cpp", "client.cpp", "colorcorrectionpanel.cpp",
              "console.cpp", "render_pch.cpp", "buildcubemaps.cpp", "debug_leafvis.cpp",
              "debugoverlay.cpp", "decals.cpp", "disp.cpp", "disp_interface.cpp", "disp_mapload.cpp",
              "gl_draw.cpp", "gl_rsurf.cpp", "gl_shader.cpp", "gl_drawlights.cpp", "gl_lightmap.cpp",
              "gl_matsysiface.cpp", "gl_rlight.cpp", "gl_rmain.cpp", "gl_rmisc.cpp", "gl_screen.cpp",
              "gl_warp.cpp", "l_studio.cpp", "matsys_interface.cpp", "modelloader.cpp")
    add_files("overlay.cpp", "r_areaportal.cpp", "r_decal.cpp", "r_linefile.cpp", "shadowmgr.cpp",
              "server_pch.cpp", "sv_ipratelimit.cpp", "sv_rcon.cpp", "sv_steamauth.cpp",
              "sv_uploaddata.cpp", "sv_uploadgamestats.cpp", "sv_main.cpp", "sv_client.cpp",
              "sv_ents_write.cpp", "sv_filter.cpp", "sv_framesnapshot.cpp", "sv_log.cpp",
              "sv_master.cpp", "sv_packedentities.cpp", "sv_plugin.cpp", "sv_precache.cpp", "precache_diagnostics.cpp",
              "sv_redirect.cpp", "sv_remoteaccess.cpp", "vengineserver_impl.cpp", "ccs.cpp",
              "baseautocompletefilelist.cpp", "baseserver.cpp", "bitbuf_errorhandler.cpp",
              "blackbox.cpp", "../public/blockingudpsocket.cpp", "../public/bsptreedata.cpp",
              "../public/builddisp.cpp", "buildnum.cpp", "changeframelist.cpp", "checksum_engine.cpp",
              "clockdriftmgr.cpp", "cl_bounded_cvars.cpp", "cmd.cpp", "cmodel.cpp", "cmodel_bsp.cpp",
              "cmodel_disp.cpp", "../public/collisionutils.cpp", "common.cpp",
              "../public/crtmemdebug.cpp", "cvar.cpp", "../public/disp_common.cpp", "disp_defs.cpp",
              "disp_helpers.cpp", "../public/disp_powerinfo.cpp", "../public/dispcoll_common.cpp",
              "downloadlistgenerator.cpp", "downloadthread.cpp", "dt.cpp", "dt_common_eng.cpp",
              "dt_encode.cpp", "dt_instrumentation.cpp", "dt_instrumentation_server.cpp",
              "dt_localtransfer.cpp", "../public/dt_recv.cpp", "dt_recv_decoder.cpp")
    add_files("dt_recv_eng.cpp", "../public/dt_send.cpp", "dt_send_eng.cpp", "dt_stack.cpp",
              "dt_test.cpp", "../public/dt_utlvector_common.cpp", "../public/dt_utlvector_recv.cpp",
              "../public/dt_utlvector_send.cpp", "enginesingleuserfilter.cpp", "enginestats.cpp",
              "enginethreads.cpp", "enginetrace.cpp", "filesystem_engine.cpp",
              "../public/filesystem_helpers.cpp", "../public/filesystem_init.cpp", "filetransfermgr.cpp",
              "gameeventmanager.cpp", "gameeventmanagerold.cpp", "gameeventtransmitter.cpp",
              "gametrace_engine.cpp", "hltvclient.cpp", "hltvclientstate.cpp", "hltvdemo.cpp",
              "hltvserver.cpp", "hltvtest.cpp", "host_cmd.cpp", "host_listmaps.cpp",
              "host_phonehome.cpp", "host_state.cpp", "initmathlib.cpp", "../common/language.cpp",
              "localnetworkbackdoor.cpp", "loadscreenupdate.cpp", "../public/lumpfiles.cpp",
              "mapreslistgenerator.cpp", "materialproxyfactory.cpp", "mem_fgets.cpp", "mod_vis.cpp",
              "modelinfo.cpp", "netconsole.cpp", "net_chan.cpp", "net_support.cpp", "net_synctags.cpp",
              "net_ws.cpp", "net_ws_queued_packet_sender.cpp", "net_steamsocketmgr.cpp",
              "../common/netmessages.cpp", "../common/steamid.cpp", "networkstringtable.cpp",
              "networkstringtableitem.cpp", "networkstringtableserver.cpp", "../public/networkvar.cpp",
              "packed_entity.cpp", "pure_server.cpp", "pr_edict.cpp", "precache.cpp", "quakedef.cpp",
              "randomstream.cpp", "../common/randoverride.cpp")
    add_files("../public/registry.cpp", "../public/sentence.cpp", "singleplayersharedmemory.cpp",
              "sound_shared.cpp", "spatialpartition.cpp", "staticpropmgr.cpp", "../public/studio.cpp",
              "sv_master_legacy.cpp", "sys_dll.cpp", "sys_dll2.cpp",
              "sys_mainwind.cpp", "testscriptmgr.cpp", "traceinit.cpp", "../public/vallocator.cpp",
              "voiceserver_impl.cpp", "vprof_engine.cpp", "vprof_record.cpp", "world.cpp",
              "../public/xzip.cpp", "../public/xunzip.cpp", "zone.cpp", "bugreporter.cpp",
              "cheatcodes.cpp", "download.cpp", "../public/editor_sendcommand.cpp",
              "host_saverestore.cpp", "keys.cpp", "lightcache.cpp", "networkstringtableclient.cpp",
              "saverestore_filesystem.cpp", "../public/scratchpad3d.cpp", "servermsghandler.cpp",
              "sys_getmodes.cpp", "vgui_askconnectpanel.cpp", "vgui_watermark.cpp", "workshop.cpp",
              "xboxsystem.cpp", "../common/sourceappinfo.cpp", "ipc_console.cpp",
              "../public/phonemeconverter.cpp", "ugc_utils.cpp", "ugc_request_manager.cpp",
              "ugc_file_info_manager.cpp", "ugc_workshop_manager.cpp", "snd_io.cpp",
              "enginesoundserver.cpp", "enginesoundclient.cpp", "engsoundservice.cpp",
              "audio/private/voice_wavefile.cpp", "audio/private/mpafile.cpp",
              "audio/private/mpaheader.cpp", "audio/private/circularbuffer.cpp", "audio/audio_pch.cpp",
              "audio/private/vox.cpp", "audio/private/snd_dev_common.cpp", "audio/private/snd_dma.cpp",
              "audio/private/snd_mixgroups.cpp", "audio/private/snd_dsp.cpp",
              "audio/private/snd_mix.cpp")
    add_files("audio/private/snd_sentence_mixer.cpp", "audio/private/snd_wave_data.cpp",
              "audio/private/snd_wave_mixer.cpp", "audio/private/snd_wave_mixer_adpcm.cpp",
              "audio/private/snd_wave_source.cpp", "audio/private/snd_wave_temp.cpp",
              "audio/private/snd_win.cpp", "audio/private/voice_gain.cpp",
              "audio/private/snd_dev_direct.cpp", "audio/private/snd_dev_wave.cpp",
              "audio/private/snd_mp3_source.cpp", "audio/private/snd_wave_mixer_mp3.cpp",
              "audio/private/vbrheader.cpp", "audio/private/voice.cpp",
              "audio/private/voice_mixer_controls.cpp", "audio/private/voice_record_dsound.cpp",
              "audio/private/voice_sound_engine_interface.cpp", "audio/private/snd_stubs.cpp",
              "../public/vgui_controls/vgui_controls.cpp", "../common/vgui/vgui_basebudgetpanel.cpp",
              "../common/vgui/vgui_budgetbargraphpanel.cpp",
              "../common/vgui/vgui_budgethistorypanel.cpp", "../common/vgui/vgui_budgetpanelshared.cpp",
              "perfuipanel.cpp", "physics2panel.cpp", "vgui_basepanel.cpp", "vgui_baseui_interface.cpp",
              "vgui_budgetpanel.cpp", "vgui_debugsystempanel.cpp", "vgui_drawtreepanel.cpp",
              "vgui_helpers.cpp", "vgui_texturebudgetpanel.cpp", "vgui_vprofgraphpanel.cpp",
              "vgui_vprofpanel.cpp", "enginetool.cpp", "toolframework.cpp", "halflife.rc")
target_end()
