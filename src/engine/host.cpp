//===== Copyright 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose: 
//
//===========================================================================//

#include "tier0/fasttimer.h"
 
#ifdef _WIN32
#if !defined(_X360)
#include "winlite.h"
#endif
#include "tier0/memdbgon.h" // needed because in release builds crtdbg.h is handled specially if use_mem_debug is defined
#include "tier0/memdbgoff.h"
#include <crtdbg.h>   // for getting at current heap size
#endif

#include "tier1/fmtstr.h"
#include "vstdlib/jobthread.h"
#include "vstdlib/random.h"
#include "vstdlib/ikeyvaluessystem.h"

#ifdef USE_SDL
	#include "appframework/ilaunchermgr.h"
	extern ILauncherMgr *g_pLauncherMgr;
#endif

#include "server.h"
#include "host_jmp.h"
#include "screen.h"
#include "keys.h"
#include "cdll_int.h"
#include "eiface.h"
#include "sv_main.h"
#include "master.h"
#include "sv_log.h"
#include "shadowmgr.h"
#include "zone.h"
#include "gl_cvars.h"
#include "sv_filter.h"
#include "ivideomode.h"
#include "vprof_engine.h"
#include "iengine.h"
#include "matchmaking/imatchframework.h"
#include "tier2/tier2.h"
#include "enginethreads.h"
#include "steam/steam_api.h"
#include "loadscreenupdate.h"
#include "datacache/idatacache.h"
#include "profile.h"

#if !defined DEDICATED
#include "voice.h"
#include "sound.h"
#endif

#include "icvar.h"

#include "sys.h"
#include "client.h"
#include "cl_pred.h"
#include "console.h"
#include "view.h"
#include "host.h"
#include "decal.h"
#include "gl_matsysiface.h"
#include "gl_shader.h"
#include "sys_dll.h"
#include "cmodel_engine.h"
#ifndef DEDICATED
#include "con_nprint.h"
#endif
#include "filesystem.h"
#include "filesystem_engine.h"
#include "filesystem/ixboxinstaller.h"
#include "tier0/etwprof.h"
#include "tier0/vcrmode.h"
#include "traceinit.h"
#include "host_saverestore.h"
#include "l_studio.h"
#include "cl_demo.h"
#include "cdll_engine_int.h"
#include "host_cmd.h"
#include "host_state.h"
#include "dt_instrumentation.h"
#include "dt_instrumentation_server.h"
#include "const.h"
#include "bitbuf_errorhandler.h"
#include "soundflags.h"
#include "enginestats.h"
#include "tier1/strtools.h"
#include "testscriptmgr.h"
#include "tmessage.h"
#include "tier0/vprof.h"
#include "tier0/icommandline.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "mapreslistgenerator.h"
#include "downloadlistgenerator.h"
#include "download.h"
#include "staticpropmgr.h"
#include "gameeventmanager.h"
#include "iprediction.h"
#include "netmessages.h"
#include "cl_main.h"
#include "hltvserver.h"
#include "hltvtest.h"
#include "sys_mainwind.h"
#include "host_phonehome.h"
#ifndef DEDICATED
#include "vgui_baseui_interface.h"
#include "cl_steamauth.h"
#endif
#include "sv_remoteaccess.h" // notifydedicatedserverui()
#include "snd_audio_source.h"
#include "sv_steamauth.h"
#include "mapreslistgenerator.h"
#include "devshotgenerator.h"
#include "sv_plugin.h"
#include "toolframework/itoolframework.h"
#include "ienginetoolinternal.h"
#include "inputsystem/iinputsystem.h"
#include "vgui_askconnectpanel.h"
#include "cvar.h"
#include "saverestoretypes.h"
#include "filesystem/iqueuedloader.h"
#include "soundservice.h"
#include "steam/isteamremotestorage.h"
#include "configmanager.h"
#include "materialsystem/idebugtextureinfo.h"
#if defined( _X360 )
#include "xbox/xbox_win32stubs.h"
#include "xbox/xbox_launch.h"
#endif
#include "audio_pch.h"

#ifdef _X360
#include "xbox/xbox_console.h"
#endif
#if defined( LINUX )
#include <locale.h>
#include "SDL.h"
#endif

#if !defined( NO_STEAM )
#include "workshop.h"
extern IWorkshop *workshop;
#endif // !NO_STEAM

#include "ixboxsystem.h"
extern IXboxSystem *g_pXboxSystem;
extern ConVar cl_cloud_settings;

#include "tier0/client_trace.h"
// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//-----------------------------------------------------------------------------
// Forward declarations
//-----------------------------------------------------------------------------
void CL_SetPagedPoolInfo();
extern char	*CM_EntityString( void );
bool XBX_SetProfileDefaultSettings( int iController );
extern ConVar host_map;
extern ConVar sv_cheats;
extern ConVar cl_logofile;

#ifdef _X360
extern ConVar host_write_last_time;
#endif

bool g_bDedicatedServerBenchmarkMode = false;

int host_frameticks = 0;
int host_tickcount = 0;
int host_currentframetick = 0;
bool g_bLowViolence = false;
static bool g_bAsyncServerHadError = false;
static bool g_bAllowSecureServers = true;

// These counters are for debugging in dumps.  If these are non-zero it may indicate some kind of 
// heap problem caused by the setjmp/longjmp error handling
int g_HostServerAbortCount = 0;
int g_HostErrorCount = 0;
int g_HostEndDemo = 0;

char g_szDefaultLogoFileName[] = "materials/vgui/logos/spray.vtf";

extern bool g_bRunningFromPerforce;

// Engine player info, no game related infos here
BEGIN_BYTESWAP_DATADESC( player_info_s )
	DEFINE_FIELD( xuid, FIELD_INTEGER_64 ),
	DEFINE_ARRAY( name, FIELD_CHARACTER, MAX_PLAYER_NAME_LENGTH ),
	DEFINE_FIELD( userID, FIELD_INTEGER ),
	DEFINE_ARRAY( guid, FIELD_CHARACTER, SIGNED_GUID_LEN + 1 ),
	DEFINE_FIELD( friendsID, FIELD_INTEGER ),
	DEFINE_ARRAY( friendsName, FIELD_CHARACTER, MAX_PLAYER_NAME_LENGTH ),
	DEFINE_FIELD( fakeplayer, FIELD_BOOLEAN ),
	DEFINE_FIELD( ishltv, FIELD_BOOLEAN ),
	DEFINE_ARRAY( customFiles, FIELD_INTEGER, MAX_CUSTOM_FILES ),
	DEFINE_FIELD( filesDownloaded, FIELD_INTEGER ),
END_BYTESWAP_DATADESC()

//------------------------------------------
enum
{
	FRAME_SEGMENT_INPUT = 0,
	FRAME_SEGMENT_CLIENT,
	FRAME_SEGMENT_SERVER,
	FRAME_SEGMENT_RENDER,
	FRAME_SEGMENT_SOUND,
	FRAME_SEGMENT_CLDLL,
	FRAME_SEGMENT_CMD_EXECUTE,
	FRAME_SEGMENT_SERVER_JOIN,

	NUM_FRAME_SEGMENTS,
};

class CFrameTimer
{
public:
	void ResetDeltas();

	CFrameTimer() : swaptime(0)
	{
		ResetDeltas();
	}

	void MarkFrame();
	void StartFrameSegment( int i )
	{
		starttime[i] = Sys_FloatTime();
	}

	void EndFrameSegment( int i )
	{
		double dt = Sys_FloatTime() - starttime[i];
		deltas[ i ] += dt;
	}
	void MarkSwapTime( )
	{
		double newswaptime = Sys_FloatTime();
		frametime = newswaptime - swaptime;
		swaptime = newswaptime;

		ComputeFrameVariability();
		g_EngineStats.SetFrameTime( frametime );
		g_EngineStats.SetFPSVariability( m_flFPSVariability );

		host_frametime_stddeviation = m_flFPSStdDeviationSeconds;
	}

	float GetServerSimulationFrameTime()
	{
		return m_flLastServerTime;
	}

private:
	enum
	{
		FRAME_HISTORY_COUNT = 50		
	};

	friend void Host_Speeds();
	void ComputeFrameVariability();

	double time_base;
	double times[9];
	double swaptime;
	double frametime;
	double m_flFPSVariability;
	double m_flFPSStdDeviationSeconds;
	double starttime[NUM_FRAME_SEGMENTS];
	double deltas[NUM_FRAME_SEGMENTS];

	float m_flLastServerTime;

	float m_pFrameTimeHistory[FRAME_HISTORY_COUNT];
	int m_nFrameTimeHistoryIndex;
};


static CFrameTimer g_HostTimes;

float Host_GetServerSimulationFrameTime()
{
	return g_HostTimes.GetServerSimulationFrameTime();
}


//------------------------------------------


float host_time = 0.0;

static ConVar	violence_hblood( "violence_hblood","1", 0, "Draw human blood" );
static ConVar	violence_hgibs( "violence_hgibs","1", 0, "Show human gib entities" );
static ConVar	violence_ablood( "violence_ablood","1", 0, "Draw alien blood" );
static ConVar	violence_agibs( "violence_agibs","1", 0, "Show alien gib entities" );

// Marked as FCVAR_USERINFO so that the server can cull CC messages before networking them down to us!!!
ConVar closecaption( "closecaption", "0", FCVAR_ARCHIVE | FCVAR_ARCHIVE_XBOX | FCVAR_USERINFO, "Enable close captioning." );
extern ConVar sv_unlockedchapters;

void Snd_Restart_f()
{
#ifndef DEDICATED
	if ( !host_initialized )
		return;

	extern bool snd_firsttime;

	CUtlVector<musicsave_t> music;

	// Ask sound system for current music tracks
	S_GetCurrentlyPlayingMusic( music );

	S_Shutdown();
	snd_firsttime = true;
	GetBaseLocalClient().ClearSounds();
	S_Init();

	for ( int i = 0; i < music.Count(); i++ )
	{
		S_RestartSong( &music[i] );
	}
	// Do this or else it won't have anything in the cache.
	if ( audiosourcecache && sv.GetMapName()[0] )
	{
		audiosourcecache->LevelInit( sv.GetMapName() );
	}

	// Flush soundscapes so they don't stop. We don't insert text in the buffer here because 
	// cl_soundscape_flush is normally cheat-protected.
	ConCommand *pCommand = (ConCommand*)dynamic_cast< const ConCommand* >( g_pCVar->FindCommand( "cl_soundscape_flush" ) );
	if ( pCommand )
	{
		char const *argv[ 1 ] = { "cl_soundscape_flush" };

		CCommand cmd( 1, argv );
		pCommand->Dispatch( cmd );
	}
#endif
}

static ConCommand snd_restart( "snd_restart", Snd_Restart_f, "Restart sound system." );

// In other C files.
void Shader_Shutdown( void );
void R_Shutdown( void );

bool g_bAbortServerSet = false;

#ifdef _WIN32
static bool s_bInitPME = false;
#endif

static ConVar mem_test_quiet( "mem_test_quiet", "0", 0, "Don't print stats when memtesting" );
static ConVar mem_test_each_frame( "mem_test_each_frame", "0", 0, "Run heap check at end of every frame\n" );

extern void Host_PrintMemoryStatus();

CON_COMMAND( mem_dump, "Dump memory stats to text file." )
{
	ConMsg("Writing memory stats to file memstats.txt\n");

#if defined( _MEMTEST )
	const char *pTest = sv.GetMapName();
	if ( !pTest || !pTest[0] )
	{
		// possibly at menu
		pTest = "unknown";
	}
	MemAlloc_SetStatsExtraInfo( pTest,"" );
#endif
	Host_PrintMemoryStatus();
	MemAlloc_DumpStats();
}

CON_COMMAND( mem_compact, "" )
{
	MemAlloc_CompactHeap();
}

CON_COMMAND( mem_incremental_compact, "" )
{
	MemAlloc_CompactIncremental();
}

CON_COMMAND( mem_eat, "" )
{
	MemAlloc_Alloc( 1024*1024 );
}

ConVar mem_incremental_compact_rate( "mem_incremental_compact_rate", ".5", FCVAR_CHEAT, "Rate at which to attempt internal heap compation" );

static bool MemTest()
{
	bool verbose = ( !mem_test_quiet.GetBool() && !mem_test_each_frame.GetBool() );
	if ( verbose )
	{
		Msg( "\nBegin mem_test\n" );
		Host_PrintMemoryStatus();
	}

	bool result = MemAlloc_CrtCheckMemory() ? true : false;

	if ( verbose )
	{
		Msg( "\nEnd mem_test\n" );
	}

	return result;
}

CON_COMMAND( mem_test, "" )
{
	MemTest();
}

static ConVar mem_test_every_n_seconds( "mem_test_every_n_seconds", "0", 0, "Run heap check at a specified interval\n" );
static ConVar singlestep( "singlestep", "0", FCVAR_CHEAT, "Run engine in single step mode ( set next to 1 to advance a frame )" );
static ConVar next( "next", "0", FCVAR_CHEAT, "Set to 1 to advance to next frame ( when singlestep == 1 )" );
// Print a debug message when the client or server cache is missed
ConVar host_showcachemiss( "host_showcachemiss", "0", 0, "Print a debug message when the client or server cache is missed." );
static ConVar mem_dumpstats( "mem_dumpstats", "0", 0, "Dump current and max heap usage info to console at end of frame ( set to 2 for continuous output )\n" );
static ConVar host_ShowIPCCallCount( "host_ShowIPCCallCount", "0", 0, "Print # of IPC calls this number of times per second. If set to -1, the # of IPC calls is shown every frame." );

ConVar vprof_server_spike_threshold( "vprof_server_spike_threshold", "999.0" );
ConVar vprof_server_thread( "vprof_server_thread", "0" );

#if defined( RAD_TELEMETRY_ENABLED )
static void OnChangeTelemetryPause ( IConVar *var, const char *pOldValue, float flOldValue )
{
	TM_PAUSE( TELEMETRY_LEVEL0, 1 );
}

static void OnChangeTelemetryResume ( IConVar *var, const char *pOldValue, float flOldValue )
{
	TM_PAUSE( TELEMETRY_LEVEL0, 0 );
}

static void OnChangeTelemetryLevel ( IConVar *var, const char *pOldValue, float flOldValue )
{
	char* pIEnd;
	const char *pLevel = (( ConVar* )var)->GetString();

	TelemetrySetLevel( strtoul( pLevel, &pIEnd, 0 ) );
}

static void OnChangeTelemetryFrameCount ( IConVar *var, const char *pOldValue, float flOldValue )
{
	char* pIEnd;
	const char *pFrameCount = (( ConVar* )var)->GetString();

	g_Telemetry.FrameCount = strtoul( pFrameCount, &pIEnd, 0 );
	Msg( " TELEMETRY: Setting Telemetry FrameCount: '%d'\n", g_Telemetry.FrameCount );
}

static void OnChangeTelemetryServer ( IConVar *var, const char *pOldValue, float flOldValue )
{
	const char *pServerAddress = (( ConVar* )var)->GetString();

	Q_strncpy( g_Telemetry.ServerAddress, pServerAddress, ARRAYSIZE( g_Telemetry.ServerAddress ) );
	Msg( " TELEMETRY: Setting Telemetry server: '%s'\n", pServerAddress );
}

static void OnChangeTelemetryZoneFilterVal ( IConVar *var, const char *pOldValue, float flOldValue )
{
	char* pIEnd;
	const char *pFilterValue = (( ConVar* )var)->GetString();

	g_Telemetry.ZoneFilterVal = strtoul( pFilterValue, &pIEnd, 0 );
	Msg( " TELEMETRY: Setting Telemetry ZoneFilterVal: '%d'\n", g_Telemetry.ZoneFilterVal );
}

static void OnChangeTelemetryDemoStart ( IConVar *var, const char *pOldValue, float flOldValue )
{
	char* pIEnd;
	const char *pVal = (( ConVar* )var)->GetString();

	g_Telemetry.DemoTickStart = strtoul( pVal, &pIEnd, 0 );
	if( g_Telemetry.DemoTickStart > 2000 )
	{
		char cmd[ 256 ]; 

		// If we're far away from the start of the demo file, then jump to ~1000 ticks before.
		Q_snprintf( cmd, sizeof( cmd ), "demo_gototick %d", g_Telemetry.DemoTickStart - 1000 ); 
		Cbuf_AddText( Cbuf_GetCurrentPlayer(), cmd, 100 ); 
	}
	Msg( " TELEMETRY: Setting Telemetry DemoTickStart: '%d'\n", g_Telemetry.DemoTickStart );
}

static void OnChangeTelemetryDemoEnd ( IConVar *var, const char *pOldValue, float flOldValue )
{
	char* pIEnd;
	const char *pVal = (( ConVar* )var)->GetString();

	g_Telemetry.DemoTickEnd = strtoul( pVal, &pIEnd, 0 );
	Msg( " TELEMETRY: Setting Telemetry DemoTickEnd: '%d'\n", g_Telemetry.DemoTickEnd );
}

ConVar telemetry_pause( "telemetry_pause", "0", 0, "Pause Telemetry", OnChangeTelemetryPause );
ConVar telemetry_resume( "telemetry_resume", "0", 0, "Resume Telemetry", OnChangeTelemetryResume );
ConVar telemetry_filtervalue( "telemetry_filtervalue", "500", 0, "Set Telemetry ZoneFilterVal (MicroSeconds)", OnChangeTelemetryZoneFilterVal );
ConVar telemetry_framecount( "telemetry_framecount", "0", 0, "Set Telemetry count of frames to capture", OnChangeTelemetryFrameCount );
ConVar telemetry_level( "telemetry_level", "0", 0, "Set Telemetry profile level: 0 being off. Hight bit set for mask: 0x8#######", OnChangeTelemetryLevel );
ConVar telemetry_server( "telemetry_server", "localhost", 0, "Set Telemetry server", OnChangeTelemetryServer );
ConVar telemetry_demostart( "telemetry_demostart", "0", 0, "When playing demo, start telemetry on tick #", OnChangeTelemetryDemoStart );
ConVar telemetry_demoend( "telemetry_demoend", "0", 0, "When playing demo, stop telemetry on tick #", OnChangeTelemetryDemoEnd );
#endif

static unsigned g_MainThreadId = ThreadGetCurrentId();

extern bool gfBackground;

static bool host_checkheap = false;

CCommonHostState host_state;


//-----------------------------------------------------------------------------

enum HostThreadMode
{
	HTM_DISABLED,
	HTM_DEFAULT,
	HTM_FORCED,
};

ConVar host_thread_mode( "host_thread_mode", IsX360() ? "1" : "0", FCVAR_DEVELOPMENTONLY, "Run the host in threaded mode, (0 == off, 1 == if multicore, 2 == force)" );
ConVar host_threaded_sound( "host_threaded_sound", ( IsX360() ) ? "1" : "0", 0, "Run the sound on a thread (independent of mix)" );
extern ConVar threadpool_affinity;
void OnChangeThreadAffinity( IConVar *var, const char *pOldValue, float flOldValue )
{
	if ( g_pThreadPool->NumThreads() )
	{
		g_pThreadPool->Distribute( threadpool_affinity.GetBool() );
	}
}

ConVar threadpool_affinity( "threadpool_affinity", "1", 0, "Enable setting affinity", 0, 0, 0, 0, &OnChangeThreadAffinity );

extern ConVar threadpool_reserve;
CThreadEvent g_ReleaseThreadReservation( true );
CInterlockedInt g_NumReservedThreads;

void ThreadPoolReserverFunction()
{
	g_ReleaseThreadReservation.Wait();
	--g_NumReservedThreads;
}

void ReserveThreads( int nToReserve )
{
	nToReserve = clamp( nToReserve, 0, g_pThreadPool->NumThreads() );
	g_ReleaseThreadReservation.Set();

	while ( g_NumReservedThreads != 0 )
	{
		ThreadSleep( 0 );
	}

	g_ReleaseThreadReservation.Reset();

	while ( nToReserve-- )
	{
		g_NumReservedThreads++;
		g_pThreadPool->QueueCall( &ThreadPoolReserverFunction )->Release();
	}

	Msg( "%d threads being reserved\n", (int)g_NumReservedThreads );
}

void OnChangeThreadReserve( IConVar *var, const char *pOldValue, float flOldValue )
{
	ReserveThreads( threadpool_reserve.GetInt() );
}

ConVar threadpool_reserve( "threadpool_reserve", "0", 0, "Consume the specified number of threads in the thread pool", 0, 0, 0, 0, &OnChangeThreadReserve );

CON_COMMAND( threadpool_cycle_reserve, "Cycles threadpool reservation by powers of 2" )
{
	int nCores = g_pThreadPool->NumThreads() + 1;
	int nAvailableCores = nCores - g_NumReservedThreads;
	Assert( nAvailableCores );
	int ratio = nCores / nAvailableCores;
	ratio *= 2;
	if ( ratio > nCores )
	{
		ReserveThreads( 0 );
	}
	else
	{
		ReserveThreads( nCores - nCores / ratio );
	}
}

CON_COMMAND( thread_test_tslist, "" )
{
	int nTests = ( args.ArgC() == 1 ) ? 10000 : atoi( args.Arg( 1 ) );
	RunTSListTests( nTests );
}

CON_COMMAND( thread_test_tsqueue, "" )
{
	int nTests = ( args.ArgC() == 1 ) ? 10000 : atoi( args.Arg( 1 ) );
	RunTSQueueTests( nTests );
}

CON_COMMAND( threadpool_run_tests, "" )
{
	int nTests = ( args.ArgC() == 1 ) ? 1 : atoi( args.Arg( 1 ) );
	for ( int i = 0; i < nTests; i++ )
	{
		RunThreadPoolTests();
	}
}

//-----------------------------------------------------------------------------

/*
A server can always be started, even if the system started out as a client
to a remote system.

A client can NOT be started if the system started as a dedicated server.
Memory is cleared / released when a server or client begins, not when they end.
*/


// Ear position + orientation
#ifndef DEDICATED
CAudioState s_AudioState;

bool CAudioState::IsAnyPlayerUnderwater() const
{
	FOR_EACH_VALID_SPLITSCREEN_PLAYER( i )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
		if ( GetPerUser().m_bIsUnderwater )
			return true;
	}
	return false;
}

AudioState_t &CAudioState::GetPerUser( int nSlot /*= -1*/ )
{
	if ( nSlot == -1 )
	{
		ASSERT_LOCAL_PLAYER_RESOLVABLE();
		return m_PerUser[ GET_ACTIVE_SPLITCREEN_SLOT() ];
	}
	return m_PerUser[ nSlot ];
}

const AudioState_t &CAudioState::GetPerUser( int nSlot /*= -1*/ ) const
{
	if ( nSlot == -1 )
	{
		ASSERT_LOCAL_PLAYER_RESOLVABLE();
		return m_PerUser[ GET_ACTIVE_SPLITCREEN_SLOT() ];
	}
	return m_PerUser[ nSlot ];
}

#endif  // DEDICATED

engineparms_t host_parms;

bool		host_initialized = false;		// true if into command execution

float		host_frametime = 0.0f;
float		host_frametime_unbounded = 0.0f;
float		host_frametime_stddeviation = 0.0f;
float		host_frametime_unscaled = 0.0f;
float		realtime;				// without any filtering or bounding

int			host_framecount;
static int	host_hunklevel;

CGameClient	*host_client;			// current client

jmp_buf 	host_abortserver;
jmp_buf 	host_abortserver_queued;
jmp_buf     host_enddemo;

static ConVar	host_profile( "host_profile","0" );

ConVar	skill( "skill", "1", FCVAR_ARCHIVE
#if !defined(LEFT4DEAD)
			  | FCVAR_ARCHIVE_XBOX | FCVAR_SS
#endif
			  , "Game skill level (1-3).", true, 1, true, 3 );			// 1 - 3
ConVar	host_timescale( "host_timescale","1.0", FCVAR_REPLICATED | FCVAR_CHEAT, "Prescale the clock by this amount." );

ConVar	host_limitlocal( "host_limitlocal", "0", 0, "Apply cl_cmdrate and cl_updaterate to loopback connection" );
ConVar	host_framerate( "host_framerate","0", FCVAR_RELEASE, "Set to lock per-frame time elapse." );
ConVar	host_speeds( "host_speeds","0", 0, "Show general system running times." );		// set for running times

#ifdef REL_TO_STAGING_MERGE_TODO							 
// Do this when merging the game DLLs so FCVAR_CHEAT can be set on them at the same time.
ConVar  developer( "developer", "0", FCVAR_CHEAT, "Set developer message level");
#else
ConVar  developer( "developer", "0", 0, "Set developer message level");
#endif

ConVar	deathmatch( "deathmatch","0", FCVAR_NOTIFY, "Running a deathmatch server." );	// 0, 1, or 2
ConVar	coop( "coop","0", FCVAR_NOTIFY, "Cooperative play." );			// 0 or 1
ConVar	r_ForceRestore( "r_ForceRestore", "0", 0 );

ConVar vcr_verbose( "vcr_verbose", "0", 0, "Write extra information into .vcr file." );

CON_COMMAND_F( display_elapsedtime, "Displays how much time has elapsed since the game started", FCVAR_CHEAT )
{
	Msg( "Elapsed time: %.2f\n", realtime );
}

#ifndef DEDICATED
void CL_CheckToDisplayStartupMenus(); // in cl_main.cpp
#endif


bool GetFileFromRemoteStorage( ISteamRemoteStorage *pRemoteStorage, const char *pszRemoteFileName, const char *pszLocalFileName )
{
	bool bSuccess = false;

	// check if file exists in Steam Cloud first
	int32 nFileSize = pRemoteStorage->GetFileSize( pszRemoteFileName );

	if ( nFileSize > 0 )
	{
		CUtlMemory<char> buf( 0, nFileSize );
		if ( pRemoteStorage->FileRead( pszRemoteFileName, buf.Base(), nFileSize ) == nFileSize )
		{
			FileHandle_t hFile = g_pFileSystem->Open( pszLocalFileName, "wb", "MOD" );
			if( hFile )
			{
				bSuccess = g_pFileSystem->Write( buf.Base(), nFileSize, hFile ) == nFileSize;
				g_pFileSystem->Close( hFile );

				if ( bSuccess )
				{
					DevMsg( "[Cloud]: SUCCEESS retrieved %s from remote storage into %s\n", pszRemoteFileName, pszLocalFileName );
				}
				else
				{
					DevMsg( "[Cloud]: FAILED retrieved %s from remote storage into %s\n", pszRemoteFileName, pszLocalFileName );
				}
			}
		}
	}

	return bSuccess;
}


void CCommonHostState::SetWorldModel( model_t *pModel )
{
	if ( worldmodel == pModel )
		return;

	worldmodel = pModel;
	if ( pModel )
	{
		worldbrush = pModel->brush.pShared;
	}
	else
	{
		worldbrush = NULL;
	}
}

#ifndef DEDICATED
void Host_SetAudioState( const AudioState_t &audioState )
{
	memcpy( &s_AudioState.GetPerUser(), &audioState, sizeof(AudioState_t) );
}
#endif

bool Host_RunningServer()
{
	return sv.IsActive();
}

bool Host_IsSinglePlayerGame( void )
{
	if ( sv.IsActive() )
	{
		return !sv.IsMultiplayer();
	}
	else
	{
#ifdef DEDICATED
		return false;
#else
		return GetBaseLocalClient().m_nMaxClients == 1;
#endif
	}
}

void Host_AbortServer()
{
	g_HostServerAbortCount++;
	if ( ThreadInMainThread() )
	{
		DevMsg( "Host_AbortServer: aborting on main thread\n" );
		longjmp( host_abortserver, 1 );
	}
	else
	{
		DevMsg( "Host_AbortServer: aborting async server\n" );
		g_bAsyncServerHadError = true;
		longjmp( host_abortserver_queued, 1 );
	}
}

/*
================
Host_EndGame
================
*/
void Host_EndGame (bool bShowMainMenu, const char *message, ...)
{
	va_list		argptr;
	char		string[1024];

	va_start (argptr,message);
	Q_vsnprintf (string,sizeof(string),message,argptr);
	va_end (argptr);
	ConMsg ("Host_EndGame: %s\n",string);

#ifndef DEDICATED
	scr_disabled_for_loading = true;
	int oldn = GetBaseLocalClient().demonum;
	GetBaseLocalClient().demonum = -1;
#endif

	Host_Disconnect(bShowMainMenu);

#ifndef DEDICATED
	GetBaseLocalClient().demonum = oldn;
#endif

	if ( sv.IsDedicated() )
	{
		Sys_Error ("Host_EndGame: %s\n",string);	// dedicated servers exit
		return;
	}
	bool bDemoEnd = false;
#ifndef DEDICATED
	if (GetBaseLocalClient().demonum != -1)
	{
		bDemoEnd = true;
	}
#endif
	if ( bDemoEnd )
	{
#ifndef DEDICATED
		CL_NextDemo ();
#endif		
		g_HostEndDemo++;
		longjmp (host_enddemo, 1);
	}
	else
	{

#ifndef DEDICATED
		scr_disabled_for_loading = false;
#endif
		if ( g_bAbortServerSet )
		{
			Host_AbortServer();
		}
	}
}

/*
================
Host_Error

This shuts down both the client and server
================
*/
void Host_Error (const char *error, ...)
{
	va_list		argptr;
	char		string[1024];
	static	bool inerror = false;

	g_HostErrorCount++;

	if (inerror)
	{
		Sys_Error ("Host_Error: recursively entered");
	}
	inerror = true;

#ifndef DEDICATED
	//	CL_WriteMessageHistory();	TODO must be done by network layer
#endif

	va_start (argptr,error);
	Q_vsnprintf(string,sizeof(string),error,argptr);
	va_end (argptr);

	if ( sv.IsDedicated() )
	{
		// dedicated servers just exit
		Sys_Error( "Host_Error: %s\n", string );
		return;
	}
	if ( !ThreadInMainThread() )
	{
		ConMsg( "\nHost_Error: %s\n\n", string );
		Host_AbortServer();
		return;
	}


#ifndef DEDICATED
	// Reenable screen updates
	SCR_EndLoadingPlaque ();		
#endif
	ConMsg( "\nHost_Error: %s\n\n", string );

	Host_Disconnect(true);

#ifndef DEDICATED
	GetBaseLocalClient().demonum = -1;
#endif

	inerror = false;

	if ( g_bAbortServerSet )
	{
		Host_AbortServer();
	}
}

#ifndef DEDICATED
class CHostSubscribeForProfileEvents : public IMatchEventsSink
{
public:
	CHostSubscribeForProfileEvents() : m_bSubscribed( false ) {}

public:
	void Subscribe( bool bSubscribe );
	virtual void OnEvent( KeyValues *pEvent );

public:
	bool m_bSubscribed;
};

void CHostSubscribeForProfileEvents::Subscribe( bool bSubscribe )
{
	if ( bSubscribe == m_bSubscribed )
		return;
	if ( !g_pMatchFramework )
		return;

	if ( bSubscribe )
		g_pMatchFramework->GetEventsSubscription()->Subscribe( this );
	else
		g_pMatchFramework->GetEventsSubscription()->Unsubscribe( this );

	m_bSubscribed = bSubscribe;
}

void CHostSubscribeForProfileEvents::OnEvent( KeyValues *pEvent )
{
	char const *szEvent = pEvent->GetName();

	if ( !Q_stricmp( szEvent, "OnProfileStorageAvailable" ) )
	{
		int iController = pEvent->GetInt( "iController" );
		Host_ReadConfiguration( iController, false );
	}
#ifdef _X360
	else if ( !Q_stricmp( szEvent, "OnProfilesChanged" ) )
	{
		Host_ResetGlobalConfiguration();
		for ( DWORD iSplitscreenSlot = 0; iSplitscreenSlot < XBX_GetNumGameUsers(); ++ iSplitscreenSlot )
		{
			Host_ResetConfiguration( XBX_GetUserId( iSplitscreenSlot ) );
		}
	}
#endif
}
#endif

void Host_SubscribeForProfileEvents( bool bSubscribe )
{
#ifndef DEDICATED
	static CHostSubscribeForProfileEvents s_HostSubscribeForProfileEvents;
	s_HostSubscribeForProfileEvents.Subscribe( bSubscribe );
#endif
}

#ifndef DEDICATED
//******************************************
// UseDefuaultBinding
//
// If the config.cfg file is not present, this
// function is called to set the default key
// bindings to match those defined in kb_def.lst
//******************************************
void UseDefaultBindings( void )
{
	FileHandle_t f;
	char szFileName[ _MAX_PATH ];
	char token[ 1024 ];
	char szKeyName[ 256 ];

	// read kb_def file to get default key binds
	Q_snprintf( szFileName, sizeof( szFileName ), "%skb_def.lst", SCRIPT_DIR );
	f = g_pFileSystem->Open( szFileName, "r");
	if ( !f )
	{
		ConMsg( "Couldn't open kb_def.lst\n" );
		return;
	}

	// read file into memory
	int size = g_pFileSystem->Size(f);
	char *startbuf = new char[ size ];
	g_pFileSystem->Read( startbuf, size, f );
	g_pFileSystem->Close( f );

	const char *buf = startbuf;
	while ( 1 )
	{
		buf = COM_ParseFile( buf, token, sizeof( token ) );
		if ( strlen( token ) <= 0 )
			break;
		Q_strncpy ( szKeyName, token, sizeof( szKeyName ) );

		buf = COM_ParseFile( buf, token, sizeof( token ) );
		if ( strlen( token ) <= 0 )  // Error
			break;

		// finally, bind key
		Key_SetBinding ( g_pInputSystem->StringToButtonCode( szKeyName ), token );
	}
	delete startbuf;		// cleanup on the way out
}

#define XBOX_CONFIG_ICEKEY		"d7f84mDe"

void Host_EncryptXboxConfig( CUtlBuffer &inBuffer, CUtlBuffer &outBuffer )
{
	// reserve signature header
	Assert( sizeof( unsigned int ) == sizeof( CRC32_t ) );
	outBuffer.PutUnsignedInt( 0 );

	// place config data
	outBuffer.Put( inBuffer.Base(), inBuffer.TellPut() );

	// Round to multiple of 8 for encrypted data only
	while ( ( outBuffer.TellPut() - sizeof( CRC32_t ) ) % 8 )
	{
		outBuffer.PutUnsignedChar( 0 );
	}

	// encrypt the data only, not the header
	unsigned char *pConfigData = (unsigned char *)outBuffer.Base() + sizeof( CRC32_t );
	int configDataLength = outBuffer.TellPut() - sizeof( CRC32_t );
	COM_EncryptBuffer( pConfigData, configDataLength, (unsigned char *)XBOX_CONFIG_ICEKEY );

	// place the crc of the encryption as the signature
	CRC32_t crc;
	CRC32_Init( &crc );
	CRC32_ProcessBuffer( &crc, pConfigData, configDataLength );
	CRC32_Final( &crc );
	outBuffer.SeekPut( CUtlBuffer::SEEK_HEAD, 0 );
	outBuffer.PutUnsignedInt( crc );
	outBuffer.SeekPut( CUtlBuffer::SEEK_TAIL, 0 );
}

bool Host_DecryptXboxConfig( unsigned char *pData, unsigned int len )
{
	if ( ( len < sizeof( CRC32_t ) + 8  ) || 
		( ( len - sizeof( CRC32_t ) ) % 8 ) )
	{
		// data not correct size for decryption
		return false;
	}

	unsigned char *pConfigData = pData + sizeof( CRC32_t );
	int configDataLength = len - sizeof( CRC32_t );

	CRC32_t crc;
	CRC32_Init( &crc );
	CRC32_ProcessBuffer( &crc, pConfigData, configDataLength );
	CRC32_Final( &crc );

	if ( crc != ( (CRC32_t *)pData)[0] )
	{
		// crc failure, do not decrypt
		return false;
	}

	COM_DecryptBuffer( pConfigData, configDataLength, (unsigned char *)XBOX_CONFIG_ICEKEY );
	
	// caller nevers sees header
	V_memcpy( pData, pConfigData, configDataLength );

	// null out trailing bytes, as the input was originally text
	V_memset( pData + len - sizeof( CRC32_t ), 0, sizeof( CRC32_t ) );

	return true;
}

static bool g_bConfigCfgExecuted[MAX_SPLITSCREEN_CLIENTS];

//-----------------------------------------------------------------------------
// Purpose: Write out our 360 exclusive settings to internal storage
//-----------------------------------------------------------------------------
void Host_WriteConfiguration_360( const int iController, bool bVideoConfig )
{
#ifdef _X360
	DevMsg( "Host_WriteConfiguration_360 for ctrlr%d (%s)\n", iController, bVideoConfig ? "video" : "controls" );

	if ( iController < 0 )
		return;

	DWORD nStorageDevice = XBX_GetStorageDeviceId( iController );
	if ( !XBX_DescribeStorageDevice( nStorageDevice ) )
		return;

	bool bGameUser = false;
	int iSlot = -1;
	for ( int k = 0; k < XBX_GetNumGameUsers(); ++ k )
	{
		int iCtrlr = XBX_GetUserId( k );
		if ( iController == iCtrlr )
		{
			if ( XBX_GetUserIsGuest( k ) )
				return;
			bGameUser = true;
			iSlot = k;
			break;
		}
	}
	if ( !bGameUser )
		return;

	float flTimeNow = Plat_FloatTime();
	float flTimeSinceLastWrite = flTimeNow - host_write_last_time.GetFloat();
	if ( flTimeSinceLastWrite <= 3.0f )
	{
		DevWarning( "Host_WriteConfiguration_360 is violating TCR, called %.2f sec since last write!\n", flTimeSinceLastWrite );
	}

	// Construct the name for our config settings for this mod
	char strFilename[MAX_PATH];
	XBX_MakeStorageContainerRoot( iController, XBX_USER_SETTINGS_CONTAINER_DRIVE, strFilename, sizeof( strFilename ) );
	int nLen = strlen( strFilename );
	Q_snprintf( strFilename + nLen, sizeof(strFilename) - nLen, ":\\%s_cfg_%s.cfg", GetCurrentMod(), bVideoConfig ? "pri" : "ss" );

	// get our keys and archive convars
	CUtlBuffer configBuff( 0, 0, CUtlBuffer::TEXT_BUFFER );
	if ( !bVideoConfig )
	{
		Key_WriteBindings( configBuff, iSlot );
	}
	cv->WriteVariables( configBuff, iSlot, !bVideoConfig );

	// only write valid data
	if ( !configBuff.TellPut() )
		return;

	// always write configs encrypted, prevents user hacks
	CUtlBuffer encryptedBinBuffer;
	Host_EncryptXboxConfig( configBuff, encryptedBinBuffer );
	g_pFileSystem->WriteFile( strFilename, NULL, encryptedBinBuffer );
	g_pXboxSystem->FinishContainerWrites( iController );

	DevMsg( "Host_WriteConfiguration_360 (%s) took %.2f sec\n", strFilename, Plat_FloatTime() - flTimeNow );
#endif
}

bool Host_WasConfigCfgExecuted( const int iController )
{
	int iIndex = iController;
	if ( iIndex < 0 )
		iIndex = 0;
	Assert( iIndex >= 0 && iIndex < MAX_SPLITSCREEN_CLIENTS );

	return g_bConfigCfgExecuted[iIndex];
}

void Host_SetConfigCfgExecuted( const int iController, bool bExecuted = true )
{
	int iIndex = iController;
	if ( iIndex < 0 )
		iIndex = 0;
	Assert( iIndex >= 0 && iIndex < MAX_SPLITSCREEN_CLIENTS );

	g_bConfigCfgExecuted[iIndex] = bExecuted;
}

void Host_ResetGlobalConfiguration()
{
#ifdef _X360
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
#endif

	// We exec our global default configuration for the 360
	Cbuf_AddText( Cbuf_GetCurrentPlayer(), "exec config.global.360.cfg game\n" );
	Cbuf_Execute();
}

void Host_ResetConfiguration( const int iController )
{
#ifdef _X360
	int iSlot = XBX_GetSlotByUserId( iController );
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( iSlot );
#endif

	// First, we exec our default configuration for the 360
	Cbuf_AddText( Cbuf_GetCurrentPlayer(), "exec config.360.cfg game\n" );
	Cbuf_Execute();

	// Get and set all our default setting we care about from the Xbox
	XBX_SetProfileDefaultSettings( iController );
}

/*
===============
Host_WriteConfiguration

Writes key bindings and archived cvars to config.cfg
===============
*/

void Host_WriteConfiguration( const int iController, const char *filename )
{
	if ( !filename )
		filename = "config.cfg";

	// Write to internal storage on the 360
	if ( IsX360() )
	{
		Host_WriteConfiguration_360( iController, false );
		return;
	}
	
	if ( !host_initialized )
	{
		return;
	}
	
	if ( Host_WasConfigCfgExecuted( iController ) == false )
	{
		return;
	}

	// If in map editing mode don't save configuration
	if (g_bInEditMode)
	{
		ConMsg( "skipping %s output when in map edit mode\n", filename );
		return;
	}

	// dedicated servers initialize the host but don't parse and set the
	// config.cfg cvars
	if ( !sv.IsDedicated() )
	{
		if ( IsPC() && Key_CountBindings() <= 1 )
		{
			ConMsg( "skipping %s output, no keys bound\n", filename );
			return;
		}

		// force any queued convar changes to flush before reading/writing them
		UpdateMaterialSystemConfig();

		// Generate a new .cfg file.
		char		szFileName[MAX_PATH];
		CUtlBuffer	configBuff( 0, 0, CUtlBuffer::TEXT_BUFFER);

		Q_snprintf( szFileName, sizeof(szFileName), "cfg/%s", filename );
		g_pFileSystem->CreateDirHierarchy( "cfg", "MOD" );
		if ( g_pFileSystem->FileExists( szFileName, "MOD" ) && !g_pFileSystem->IsFileWritable( szFileName, "MOD" ) )
		{
			ConMsg( "Config file %s is read-only!!\n", szFileName );
			return;
		}
		
		// Always throw away all keys that are left over.
		configBuff.Printf( "unbindall\n" );

		Key_WriteBindings( configBuff );
		cv->WriteVariables( configBuff );

#if !defined( DEDICATED )
		bool down;
		for ( int hh = 0; hh < host_state.max_splitscreen_players; ++hh )
		{
			ACTIVE_SPLITSCREEN_PLAYER_GUARD( hh );
			if ( g_ClientDLL->IN_IsKeyDown( "in_jlook", down ) && down )
			{
				configBuff.Printf( "cmd%d +jlook\n", hh+1 );
			}
		}
#endif // DEDICATED

		if ( !configBuff.TellMaxPut() )
		{
			// nothing to write
			return;
		}

#if defined(NO_STEAM)
		AssertMsg( false, "SteamCloud not available on Xbox 360. Badger Martin to fix this." );
#else
		ISteamRemoteStorage *pRemoteStorage = !CommandLine()->FindParm( "-localbaseline" ) && !CommandLine()->FindParm( "-readonlyaddons" ) && !CommandLine()->FindParm( "-testworkshop" ) && SteamClient() ?(ISteamRemoteStorage *)SteamClient()->GetISteamGenericInterface(
			SteamAPI_GetHSteamUser(), SteamAPI_GetHSteamPipe(), STEAMREMOTESTORAGE_INTERFACE_VERSION ):NULL;

		if ( pRemoteStorage )
		{
			int32 availableBytes, totalBytes = 0;
			if ( pRemoteStorage->GetQuota( &totalBytes, &availableBytes ) )
			{
				if ( totalBytes > 0 )
				{

					if ( cl_cloud_settings.GetInt() != -1 && ( cl_cloud_settings.GetInt() & STEAMREMOTESTORAGE_CLOUD_CONFIG ) )
					{
						// TODO put MOD dir in pathname
						if ( pRemoteStorage->FileWrite( szFileName, configBuff.Base(), configBuff.TellMaxPut() ) )
						{
							DevMsg( "[Cloud]: SUCCEESS saving %s in remote storage\n", szFileName );
						}
						else
						{
							// probably a quota issue. TODO what to do ?
							DevMsg( "[Cloud]: FAILED saving %s in remote storage\n", szFileName );
						}
					}

					if ( cl_cloud_settings.GetInt() != -1 && ( cl_cloud_settings.GetInt() & STEAMREMOTESTORAGE_CLOUD_SPRAY ) )
					{
						// write the current logo file
						char szLogoFileName[MAX_PATH]; 
						Q_strncpy( szLogoFileName, cl_logofile.GetString(), sizeof(szLogoFileName) ); // .vtf file

						if ( g_pFileSystem->FileExists( szLogoFileName, "MOD" ) )
						{
							// store logo .VTF file
							FileHandle_t hFile = g_pFileSystem->Open( szLogoFileName, "rb", "MOD" );
							if ( FILESYSTEM_INVALID_HANDLE != hFile )
							{
								unsigned int unSize = g_pFileSystem->Size( hFile );

								byte *pBuffer = (byte*) malloc( unSize );
								if ( g_pFileSystem->Read( pBuffer, unSize, hFile ) == unSize )
								{
									Q_SetExtension( g_szDefaultLogoFileName, ".vtf", sizeof(g_szDefaultLogoFileName) );
									pRemoteStorage->FileWrite( g_szDefaultLogoFileName, pBuffer, unSize );
								}
								free( pBuffer );
								g_pFileSystem->Close( hFile );
							}

							// store logo .VMT file
							Q_SetExtension( szLogoFileName, ".vmt", sizeof(szLogoFileName) );
							hFile = g_pFileSystem->Open( szLogoFileName, "rb", "MOD" );
							if ( FILESYSTEM_INVALID_HANDLE != hFile )
							{
								unsigned int unSize = g_pFileSystem->Size( hFile );

								byte *pBuffer = (byte*) malloc( unSize );
								if ( g_pFileSystem->Read( pBuffer, unSize, hFile ) == unSize )
								{
									Q_SetExtension( g_szDefaultLogoFileName, ".vmt", sizeof(g_szDefaultLogoFileName) );
									pRemoteStorage->FileWrite( g_szDefaultLogoFileName, pBuffer, unSize );
								}
								free( pBuffer );
								g_pFileSystem->Close( hFile );
							}
						}
					}
				}
			}

			// even if SteamCloud worked we still safe the same file locally
		}
#endif


		// make a persistent copy that async will use and free
		char *tempBlock = new char[configBuff.TellMaxPut()];
		Q_memcpy( tempBlock, configBuff.Base(), configBuff.TellMaxPut() );

		// async write the buffer, and then free it
		g_pFileSystem->AsyncWrite( szFileName, tempBlock, configBuff.TellMaxPut(), true );

		ConMsg( "Host_WriteConfiguration: Wrote %s\n", szFileName );
	}
}

//-----------------------------------------------------------------------------
// Purpose: Retrieve and set any defaults from the user's gamer profile
//-----------------------------------------------------------------------------
bool XBX_SetProfileDefaultSettings( int iController )
{
	// These defined values can't play nicely with the PC, so we need to ignore them for that build target
#ifdef _X360
	UserProfileData upd = {0};
	if ( IPlayerLocal *pPlayerLocal = g_pMatchFramework->GetMatchSystem()->GetPlayerManager()->GetLocalPlayer( iController ) )
	{
		upd = pPlayerLocal->GetPlayerProfileData();
	}

	//
	// Skill
	//

	int nSkillSetting = upd.difficulty;
	int nResultSkill = 2;
	switch( nSkillSetting )
	{
	case XPROFILE_GAMER_DIFFICULTY_HARD:
		nResultSkill = 3;
		break;
	
	case XPROFILE_GAMER_DIFFICULTY_EASY:
	default:
		nResultSkill = 1;
		break;
	}

	// If the mod has no difficulty setting, only easy is allowed
	KeyValues *modinfo = new KeyValues("ModInfo");
	if ( modinfo->LoadFromFile( g_pFileSystem, "gameinfo.txt" ) )
	{
		if ( stricmp(modinfo->GetString("nodifficulty", "0"), "1") == 0 )
			nResultSkill = 1;
	}
	modinfo->deleteThis();

	char szScratch[MAX_PATH];
	Q_snprintf( szScratch, sizeof(szScratch), "skill %d", nResultSkill );
	Cbuf_AddText( Cbuf_GetCurrentPlayer(), szScratch );

	// 
	// Movement control
	//

	int nMovementControl = ( upd.action_movementcontrol == XPROFILE_ACTION_MOVEMENT_CONTROL_L_THUMBSTICK ) ? 0 : 1;

	Q_snprintf( szScratch, sizeof(szScratch), "joy_movement_stick %d", nMovementControl );
	Cbuf_AddText( Cbuf_GetCurrentPlayer(), szScratch );

	Cbuf_AddText( Cbuf_GetCurrentPlayer(), "joyadvancedupdate" );

	// 
	// Y-Inversion
	//

	int nYinvert = upd.yaxis;
	
	Q_snprintf( szScratch, sizeof(szScratch), "joy_inverty %d", nYinvert );
	Cbuf_AddText( Cbuf_GetCurrentPlayer(), szScratch );
	
	//
	// Vibration control
	//

	int nVibration = ( upd.vibration != 0 ) ? 1 : 0;

	Q_snprintf( szScratch, sizeof(szScratch), "cl_rumblescale %d", nVibration );
	Cbuf_AddText( Cbuf_GetCurrentPlayer(), szScratch );

	// Execute all commands we've queued up
	Cbuf_Execute();
#endif // _X360

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: Read our configuration from the 360, filling in defaults on our first run
//-----------------------------------------------------------------------------
void Host_ReadConfiguration_360( const int iController )
{
#ifdef _X360
	if ( iController < 0 )
		return;

	int iSlot = XBX_GetSlotByUserId( iController );

	DevMsg( "Host_ReadConfiguration_360 maps ctrlr%d to slot%d\n", iController, iSlot );

	ACTIVE_SPLITSCREEN_PLAYER_GUARD( iSlot );
	
	DWORD nStorageDevice = XBX_GetStorageDeviceId( iController );
	if ( !XBX_DescribeStorageDevice( nStorageDevice ) )
		return;

	// Build the config name we're looking for
	char strFileName[MAX_PATH];
	char szCommand[MAX_PATH];
	
	XBX_MakeStorageContainerRoot( iController, XBX_USER_SETTINGS_CONTAINER_DRIVE, strFileName, sizeof( strFileName ) );
	int nLen = strlen( strFileName );

	// Call through normal API function once the content container is opened
	Q_snprintf( strFileName + nLen, sizeof(strFileName) - nLen, ":\\%s_cfg_ss.cfg", GetCurrentMod() );
	if ( CommandLine()->CheckParm( "-forcexboxreconfig" ) ||
		 g_pFileSystem->FileExists( strFileName ) == false )
	{
		// Nothing to do, user does not have a config,
		// defaults will be used next time unless they change
		// their settings and save config
	}
	else
	{
		// Otherwise, exec the user settings stored on the 360
		Q_snprintf( szCommand, sizeof( szCommand ), "cmd%d exec %s_cfg_ss.cfg x360\n", iSlot + 1, GetCurrentMod() );
		Cbuf_AddText( Cbuf_GetCurrentPlayer(), szCommand );
	}
	
	if ( XBX_GetPrimaryUserId() == iController )
	{
		// Call through normal API function once the content container is opened
		Q_snprintf( strFileName + nLen, sizeof(strFileName) - nLen, ":\\%s_cfg_pri.cfg", GetCurrentMod() );
		if ( CommandLine()->CheckParm( "-forcexboxreconfig" ) ||
			g_pFileSystem->FileExists( strFileName ) == false )
		{
			// Nothing to do, user does not have a config,
			// defaults will be used next time unless they change
			// their settings and save config
		}
		else
		{
			// Exec the video config as well
			Q_snprintf( szCommand, sizeof( szCommand ), "cmd%d exec %s_cfg_pri.cfg x360\n", iSlot + 1, GetCurrentMod() );
			Cbuf_AddText( Cbuf_GetCurrentPlayer(), szCommand );
		}
	}

	Cbuf_Execute();
#endif // _X360
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : false - 
//-----------------------------------------------------------------------------
void Host_ReadConfiguration( const int iController, const bool readDefault )
{
	if ( sv.IsDedicated() )
		return;

	// Rebind keys and set cvars
	if ( !g_pFileSystem )
	{
		Sys_Error( "Host_ReadConfiguration:  g_pFileSystem == NULL\n" );
	}

	// Handle the 360 case
#ifdef _X360
	{
		Host_ReadConfiguration_360( iController );
		return;
	}
#else
	bool saveconfig = false;

	ISteamRemoteStorage *pRemoteStorage = !CommandLine()->FindParm( "-localbaseline" ) && !CommandLine()->FindParm( "-readonlyaddons" ) && !CommandLine()->FindParm( "-testworkshop" ) && SteamClient() ?(ISteamRemoteStorage *)SteamClient()->GetISteamGenericInterface(
		SteamAPI_GetHSteamUser(), SteamAPI_GetHSteamPipe(), STEAMREMOTESTORAGE_INTERFACE_VERSION ):NULL;

	if ( pRemoteStorage )
	{
		// if cloud settings is default but remote storage does not exist yet, set it to sync all because this is the first
		// computer the game is run on--default to copying everything to the cloud
		if ( cl_cloud_settings.GetInt() == -1 && !pRemoteStorage->FileExists( "cfg/config.cfg" ) )
		{
			DevMsg( "[Cloud]: Default setting with remote data non-existent, sync all\n" );
			cl_cloud_settings.SetValue( STEAMREMOTESTORAGE_CLOUD_ALL );
		}

		if ( cl_cloud_settings.GetInt() != -1 && ( cl_cloud_settings.GetInt() & STEAMREMOTESTORAGE_CLOUD_CONFIG ) )
		{
			// config files are run through the exec command which got pretty complicated with all the splitscreen
			// stuff. Steam UFS doens't support split screen well (2 users ?)
			GetFileFromRemoteStorage( pRemoteStorage, "cfg/config.cfg", "cfg/config.cfg" );
		}
	}

	if ( g_pFileSystem->FileExists( "//mod/cfg/config.cfg" ) )
	{
		Cbuf_AddText( Cbuf_GetCurrentPlayer(), "exec config.cfg mod\n" );
	}
	else
	{
		Cbuf_AddText( Cbuf_GetCurrentPlayer(), "exec config_default.cfg\n" );
		saveconfig = true;
	}
	
	Cbuf_Execute();

	if ( pRemoteStorage )
	{
		if ( cl_cloud_settings.GetInt() != -1 && ( cl_cloud_settings.GetInt() & STEAMREMOTESTORAGE_CLOUD_SPRAY ) )
		{
			char szLogoFileName[MAX_PATH]; 
			Q_strncpy( szLogoFileName, cl_logofile.GetString(), sizeof(szLogoFileName) );

			// get logo .VTF file
			Q_SetExtension( szLogoFileName, ".vtf", sizeof(szLogoFileName) );
			Q_SetExtension( g_szDefaultLogoFileName, ".vtf", sizeof(g_szDefaultLogoFileName) );
			GetFileFromRemoteStorage( pRemoteStorage, g_szDefaultLogoFileName, szLogoFileName );

			// get logo .VMT file
			Q_SetExtension( g_szDefaultLogoFileName, ".vmt", sizeof(g_szDefaultLogoFileName) );
			Q_SetExtension( szLogoFileName, ".vmt", sizeof(szLogoFileName) );
			GetFileFromRemoteStorage( pRemoteStorage, g_szDefaultLogoFileName, szLogoFileName );
		}
	}

	// check to see if we actually set any keys, if not, load defaults from kb_def.lst
	// so we at least have basics setup.
	int nNumBinds = Key_CountBindings();
	if ( nNumBinds == 0 )
	{
		UseDefaultBindings();
	}

	Key_SetBinding( KEY_ESCAPE, "cancelselect" );

	// Make sure that something is always bound to console
	if (NULL == Key_NameForBinding("toggleconsole"))
	{
		// If nothing is bound to it then bind it to '
		Key_SetBinding( KEY_BACKQUOTE, "toggleconsole" );
	}

	SetupDefaultAskConnectAcceptKey();

	Host_SetConfigCfgExecuted( iController );

	if ( saveconfig )
	{
		// An ugly hack, but we can probably save this safely
		bool saveinit = host_initialized;
		host_initialized = true;
		Host_WriteConfiguration( iController, "config.cfg" );
		host_initialized = saveinit;
	}
#endif
}

CON_COMMAND( host_writeconfig, "Store current settings to config.cfg (or specified .cfg file)." )
{
	if ( args.ArgC() > 2 )
	{
		ConMsg( "Usage:  writeconfig <filename.cfg>\n" );
		return;
	}

	if ( args.ArgC() == 2 )
	{
		char const *filename = args[ 1 ];
		if ( !filename || !filename[ 0 ] )
		{
			return;
		}

		char outfile[ MAX_QPATH ];
		// Strip path and extension from filename
		Q_FileBase( filename, outfile, sizeof( outfile ) );
		Host_WriteConfiguration( -1, va( "%s.cfg", outfile ) );
	}
	else
	{
		Host_WriteConfiguration( -1, "config.cfg" );
	}
}

CON_COMMAND( host_writeconfig_ss, "Store current settings to config.cfg (or specified .cfg file) with first param as splitscreen index." )
{
	if ( args.ArgC() <= 1 || args.ArgC() > 3)
	{
		ConMsg( "Usage:  writeconfig <controller index> <filename.cfg>\n" );
		return;
	}

	if ( args.ArgC() == 3 )
	{
		char const *filename = args[ 2 ];
		if ( !filename || !filename[ 0 ] )
		{
			return;
		}

		char outfile[ MAX_QPATH ];
		// Strip path and extension from filename
		Q_FileBase( filename, outfile, sizeof( outfile ) );

		int controller = atoi( args[1] );

		Host_WriteConfiguration( controller, va( "%s.cfg", outfile ) );
	}
	else if ( args.ArgC() == 2 )
	{
		int controller = atoi( args[1] );
		Host_WriteConfiguration( controller, "config.cfg" );
	}
	else
	{
		Host_WriteConfiguration( -1, "config.cfg" );
	}
}

#ifdef _X360
CON_COMMAND( host_writeconfig_video_ss, "Store current video settings to config.cfg (or specified .cfg file) with first param as controller index." )
{
	if ( args.ArgC() != 2 )
	{
		ConMsg( "Usage:  writeconfig <controller index>\n" );
		return;
	}

	int controller = atoi( args[1] );
	Host_WriteConfiguration_360( controller, true );
}
#endif

#endif

//-----------------------------------------------------------------------------
// Purpose: Does a quick parse of the config.cfg to read cvars that
//			need to be read before any games systems are initialized
//			assumes only cvars and filesystem are initialized
//-----------------------------------------------------------------------------
void Host_ReadPreStartupConfiguration()
{
	FileHandle_t f = NULL;
	if ( IsX360() )
	{
		// 360 config is less restrictive and can be anywhere in the game path
		f = g_pFileSystem->Open( "//game/cfg/config.360.cfg", "rt" );
	}
	else
	{
		f = g_pFileSystem->Open( "//mod/cfg/config.cfg", "rt" );
	}

	if ( !f )
		return;

	// read file into memory
	int size = g_pFileSystem->Size(f);
	char *configBuffer = new char[ size + 1 ];
	g_pFileSystem->Read( configBuffer, size, f );
	configBuffer[size] = 0;
	g_pFileSystem->Close( f );

	// parse out file
	static const char *s_PreStartupConfigConVars[] =
	{
		"sv_unlockedchapters",		// needed to display the startup graphic while loading
		"snd_legacy_surround",		// needed to init the sound system
		"gameui_xbox",				// needed to initialize the correct UI
		"save_in_memory",			// needed to preread data from the correct location in UI
		"closecaption",				// needed to determine whether to show captions in opening movie
		"windows_speaker_config"
	};

	// loop through looking for all the cvars to apply
	for (int i = 0; i < ARRAYSIZE(s_PreStartupConfigConVars); i++)
	{
		const char *search = Q_stristr(configBuffer, s_PreStartupConfigConVars[i]);
		if (search)
		{
			// read over the token
			search = COM_Parse(search);

			// read the value
			COM_Parse(search);

			// apply the value
			ConVar *var = (ConVar *)g_pCVar->FindVar( s_PreStartupConfigConVars[i] );
			if ( var )
			{
				var->SetValue( com_token );
			}
		}
	}

#ifndef DEDICATED
	// initialize language through steam/xbox
	//  need to do this before CL_Init() otherwise we won't know the language
	//  for the intro movie!
	CL_InitLanguageCvar();
#endif

	// free
	delete [] configBuffer;
}

void Host_RecomputeSpeed_f( void )
{
	ConMsg( "Recomputing clock speed...\n" );

	CClockSpeedInit::Init();
	ConMsg( "Clock speed: %.0f Mhz\n", CFastTimer::GetClockSpeed() / 1000000.0 );
}

static ConCommand recompute_speed( "recompute_speed", Host_RecomputeSpeed_f, "Recomputes clock speed (for debugging purposes).", FCVAR_CHEAT );

void DTI_Flush_f()
{
	DTI_Flush();
	ServerDTI_Flush();
	FlushDeltaBitsTrackingData();
}

static ConCommand dti_flush( "dti_flush", DTI_Flush_f, "Write out the datatable instrumentation files (you must run with -dti for this to work)." );

/*
==================
Host_ShutdownServer

This only happens at the end of a game, not between levels
==================
*/
void Host_ShutdownServer( void )
{
	if ( !sv.IsActive() )
		return;

	if ( IGameEvent *event = g_GameEventManager.CreateEvent( "server_pre_shutdown" ) )
	{
		event->SetString( "reason", "restart" );
		g_GameEventManager.FireEvent( event );
	}

	// clear structures
#if !defined( DEDICATED )
	g_pShadowMgr->LevelShutdown();
#endif
	StaticPropMgr()->LevelShutdown();

	Host_FreeStateAndWorld( true );
	sv.Shutdown();// sv.Shutdown() references some heap memory, so run it before Host_FreeToLowMark()
	Host_FreeToLowMark( true ); 

	if ( IGameEvent *event = g_GameEventManager.CreateEvent( "server_shutdown" ) )
	{
		event->SetString( "reason", "restart" );
		g_GameEventManager.FireEvent( event );
	}

	g_Log.Close();
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : time - 
// Output : bool
//-----------------------------------------------------------------------------
void Host_AccumulateTime( float dt )
{
	// Accumulate some time
	realtime += dt;
	bool bUseNormalTickTime = true;
#if !defined(DEDICATED)
	if ( demoplayer->IsPlayingTimeDemo() )
		bUseNormalTickTime = false;
#endif
	if ( g_bDedicatedServerBenchmarkMode )
		bUseNormalTickTime = false;

	if ( bUseNormalTickTime )
	{
		host_frametime	= dt;
	}
	else
	{
		// Used to help increase reproducibility of timedemos
		host_frametime	= host_state.interval_per_tick;
	}

	float flHostTimescale = 1.0f;
	float flGameTimescale = 1.0f;

	if ( host_timescale.GetFloat() > 0.0f 
#if !defined(DEDICATED)
		&& CanCheat() 
#endif
		)
	{
		// We are allowed to modify this convar!
		flHostTimescale = host_timescale.GetFloat();
	}

	if ( flGameTimescale > 0.0f )
	{
		flGameTimescale = sv.GetTimescale();
	}

	float fullscale = flHostTimescale * flGameTimescale;

#if !defined(DEDICATED)
	if ( demoplayer->IsPlayingBack() )
	{
		// adjust time scale if playing back demo
		fullscale *= demoplayer->GetPlaybackTimeScale();
	}
#endif

#if 1
	if ( host_framerate.GetFloat() != 0 
#if !defined(DEDICATED)
		&& ( CanCheat() || demoplayer->IsPlayingBack() ) 
#endif
		)
	{	
		float fps = host_framerate.GetFloat();
		if ( fps > 1 )
		{
			fps = 1.0f/fps;
		}
		else if ( fps < -1 )
		{
			fps = 1.0f/fabsf(fps);
			if ( fps > dt )
			{
				fps = dt;
			}
		}
		host_frametime = fps;
		host_frametime_unbounded = host_frametime;
		host_frametime_unscaled = host_frametime;
	}
	else if ( fullscale != 1.0f )
	{
		host_frametime_unscaled = host_frametime;
		host_frametime *= fullscale;

		host_frametime_unbounded = host_frametime;

#ifndef NO_TOOLFRAMEWORK
		if ( CommandLine()->CheckParm( "-tools" ) == NULL )
		{
#endif // !NO_TOOLFRAMEWORK
			host_frametime = MIN( host_frametime, MAX_FRAMETIME * fullscale);
			host_frametime_unscaled = MIN( host_frametime_unscaled, MAX_FRAMETIME );
			host_frametime_unscaled = MAX( host_frametime_unscaled, MIN_FRAMETIME );
#ifndef NO_TOOLFRAMEWORK
		}
		else
		{
			host_frametime = MIN( host_frametime, MAX_TOOLS_FRAMETIME * fullscale);
			host_frametime_unscaled = MIN( host_frametime_unscaled, MAX_TOOLS_FRAMETIME );
			host_frametime_unscaled = MAX( host_frametime_unscaled, MIN_TOOLS_FRAMETIME );
		}
#endif // !NO_TOOLFRAMEWORK
	}
	else
#ifndef NO_TOOLFRAMEWORK
		if ( CommandLine()->CheckParm( "-tools" ) != NULL )
		{
			host_frametime_unbounded = host_frametime;
			host_frametime = MIN( host_frametime, MAX_TOOLS_FRAMETIME );
			host_frametime = MAX( host_frametime, MIN_TOOLS_FRAMETIME );
			host_frametime_unscaled = host_frametime;
		}
		else
#endif // !NO_TOOLFRAMEWORK
	{	// don't allow really long or short frames
		host_frametime_unbounded = host_frametime;
		host_frametime = MIN( host_frametime, MAX_FRAMETIME );
		host_frametime = MAX( host_frametime, MIN_FRAMETIME );
		host_frametime_unscaled = host_frametime;
	}
#endif // 1

	// Adjust the client clock very slightly to keep it in line with the server clock.
#ifndef DEDICATED
	float adj = GetBaseLocalClient().GetClockDriftMgr().AdjustFrameTime( host_frametime ) - host_frametime;
	host_frametime += adj;
	host_frametime_unbounded += adj;
	host_frametime_unscaled += adj;
#endif
	if ( g_pSoundServices )									// not present on linux server
		g_pSoundServices->SetSoundFrametime(dt, host_frametime);

}

#define FPS_AVG_FRAC 0.9f

float g_fFramesPerSecond = 0.0f;

/*
==================
Host_PostFrameRate
==================
*/
void Host_PostFrameRate( float frameTime )
{
	frameTime = clamp( frameTime, 0.0001f, 1.0f );

	float fps = 1.0f / frameTime;
	g_fFramesPerSecond = g_fFramesPerSecond * FPS_AVG_FRAC + ( 1.0f - FPS_AVG_FRAC ) * fps;
}

/*
==================
Host_GetHostInfo
==================
*/
void Host_GetHostInfo(float *fps, int *nActive, int *nMaxPlayers, char *pszMap, int maxlen )
{
	// Count clients, report 
	int clients = sv.GetNumClients();

	*fps = g_fFramesPerSecond;
	*nActive = clients;

	if (pszMap)
	{
		if (sv.m_szMapname && sv.m_szMapname[0])
			Q_strncpy(pszMap, sv.m_szMapname, maxlen );
		else
			pszMap[0] = '\0';
	}

	*nMaxPlayers = sv.GetMaxClients();
}

static bool AppearsNumeric( char const *in )
{
	char const *p = in;
	int special[ 3 ];
	Q_memset( special, 0, sizeof( special ) );

	for ( ; *p; p++ )
	{
		if ( *p == '-' )
		{
			special[0]++;
			continue;
		}

		if ( *p == '+' )
		{
			special[1]++;
			continue;
		}

		if ( *p >= '0' && *p <= '9' )
		{
			continue;
		}

		if ( *p == '.' )
		{
			special[2]++;
			continue;
		}

		return false;
	}

	// Can't have multiple +, -, or decimals
	for ( int i = 0; i < 3; i++ )
	{
		if ( special[ i ] > 1 )
			return false;
	}

	// can't be + and - at same time
	if ( special[ 0 ] && special[ 1 ] )
		return false;

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: If the value is numeric, remove unnecessary trailing zeros
// Input  : *invalue - 
// Output : char const
//-----------------------------------------------------------------------------
char const * Host_CleanupConVarStringValue( char const *invalue )
{
	static char clean[ 256 ];

	Q_snprintf( clean, sizeof( clean ), "%s", invalue );

	// Don't mess with empty string
	// Otherwise, if it appears numeric and has a decimal, try to strip all zeroes after decimal
	if ( Q_strlen( clean ) >= 1 && AppearsNumeric( clean ) && Q_strstr( clean, "." ) )
	{
		char *end = clean + strlen( clean ) - 1;
		while ( *end && end >= clean )
		{
			// Removing trailing zeros
			if ( *end != '0' )
			{
				// Remove decimal, zoo
				if ( *end == '.' )
				{
					if ( end == clean )
					{
						*end = '0';
					}
					else
					{
						*end = 0;
					}
				}
				break;
			}

			*end-- = 0;
		}
	}

	return clean;
}

int Host_CountVariablesWithFlags( int flags, bool nonDefault )
{
	int c = 0;
	ICvar::Iterator iter( g_pCVar );
	for ( iter.SetFirst() ; iter.IsValid() ; iter.Next() )
	{
		ConCommandBase *var = iter.Get();
		if ( var->IsCommand() )
			continue;

		const ConVar *cvar = ( const ConVar * )var;

		if ( !cvar->IsFlagSet( flags ) )
			continue;

		// It's == to the default value, don't count
		if ( nonDefault && !Q_strcasecmp( cvar->GetDefault(), cvar->GetString() ) )
			continue;

		++c;
	}

	return c;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : msg - 
//-----------------------------------------------------------------------------
void Host_BuildUserInfoUpdateMessage( int nSplitScreenSlot, CUtlVector< NetMessageCvar_t > &rCvarList, bool nonDefault )
{
	// Slot 0 does the easy version, all userinfo, except _ADDED ones
	int nRequiredFlags = FCVAR_USERINFO;
	int nDisallowedFlags = FCVAR_SS_ADDED;

	if ( nSplitScreenSlot != 0 )
	{
		// Slot one only looks at added ones
		nDisallowedFlags = FCVAR_SS;
		nRequiredFlags = FCVAR_USERINFO | FCVAR_SS_ADDED;
	}

	int count = Host_CountVariablesWithFlags( nRequiredFlags, nonDefault );
	// Nothing to send
	if ( count <= 0 )
		return;
	ICvar::Iterator iter( g_pCVar );
	for ( iter.SetFirst() ; iter.IsValid() ; iter.Next() )
	{
		ConCommandBase *var = iter.Get();
		if ( var->IsCommand() )
			continue;

		const ConVar *cvar = ( const ConVar * )var;

		if ( !cvar->IsFlagSet( nRequiredFlags ) || cvar->IsFlagSet( nDisallowedFlags ) )
			continue;

		// It's == to the default value, don't count
		if ( nonDefault && !Q_strcasecmp( cvar->GetDefault(), cvar->GetString() ) )
			continue;

		if ( cvar->GetSplitScreenPlayerSlot() != nSplitScreenSlot )
			continue;

		NetMessageCvar_t acvar;

		Q_strncpy( acvar.name, cvar->GetBaseName(), MAX_OSPATH );
		Q_strncpy( acvar.value, Host_CleanupConVarStringValue( cvar->GetString() ), MAX_OSPATH );

		rCvarList.AddToTail( acvar );
	}

	// Too many to send, error out and have mod author get a clue.
	if ( rCvarList.Count() > 255 )
	{
		Sys_Error( "Engine only supports 255 ConVars marked %i\n", FCVAR_USERINFO );
		return;
	}

	// Make sure this count matches original one
	Assert( rCvarList.Count() <= count );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : msg - 
//-----------------------------------------------------------------------------
void Host_BuildConVarUpdateMessage( CUtlVector< NetMessageCvar_t > &rCvarList, int flags, bool nonDefault )
{
	int count = Host_CountVariablesWithFlags( flags, nonDefault );

	// Nothing to send
	if ( count <= 0 )
		return;

	// Too many to send, error out and have mod author get a clue.
	if ( count > 255 )
	{
		Sys_Error( "Engine only supports 255 ConVars marked %i\n", flags );
		return;
	}

	ICvar::Iterator iter( g_pCVar );
	for ( iter.SetFirst() ; iter.IsValid() ; iter.Next() )
	{
		ConCommandBase *var = iter.Get();
		if ( var->IsCommand() )
			continue;

		const ConVar *cvar = ( const ConVar * )var;

		if ( !cvar->IsFlagSet( flags ) )
			continue;

		// It's == to the default value, don't count
		if ( nonDefault && !Q_strcasecmp( cvar->GetDefault(), cvar->GetString() ) )
			continue;

		NetMessageCvar_t acvar;

		Q_strncpy( acvar.name, cvar->GetName(), MAX_OSPATH );
		Q_strncpy( acvar.value, Host_CleanupConVarStringValue( cvar->GetString() ), MAX_OSPATH );

		rCvarList.AddToTail( acvar );
	}

	// Make sure this count matches original one!!!
	Assert( rCvarList.Count() == count );
}

#if  !defined( DEDICATED )
// FIXME: move me somewhere more appropriate
void CL_SendVoicePacket(bool bFinal)
{
#if !defined( NO_VOICE )
	if ( !Voice_IsRecording() )
		return;

	CLC_VoiceData voiceMsg;

	// Get whatever compressed data there is and and send it.
	char uchVoiceData[2048];

	voiceMsg.m_DataOut.StartWriting( uchVoiceData, sizeof(uchVoiceData) );	

	voiceMsg.m_nLength = Voice_GetCompressedData( uchVoiceData, sizeof(uchVoiceData), bFinal ) * 8;

	if( !voiceMsg.m_nLength )
		return;

	voiceMsg.m_DataOut.SeekToBit( voiceMsg.m_nLength );	 // set correct writing position

	if ( GetBaseLocalClient().IsActive() )
	{
		GetBaseLocalClient().m_NetChannel->SendNetMsg( voiceMsg );
	}
#endif
}

#if defined ( _X360 )
void CL_ProcessXboxVoiceData()
{
	if ( Audio_GetXVoice() == NULL )
		return;

	for ( int k = 0; k < XBX_GetNumGameUsers(); ++ k )
	{
		int iCtrlr = XBX_GetUserId( k );
		
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( k );

		if ( Audio_GetXVoice()->VoiceUpdateData( iCtrlr ) )
		{
			if ( GetLocalClient( k ).IsActive() )
			{
				Audio_GetXVoice()->VoiceSendData( iCtrlr, GetLocalClient( k ).m_NetChannel );
			}
		}
	}
}

#endif

void CL_ProcessVoiceData()
{
	VPROF_BUDGET( "CL_ProcessVoiceData", VPROF_BUDGETGROUP_OTHER_NETWORKING );

#if !defined( NO_VOICE )
	Voice_Idle(host_frametime);
	CL_SendVoicePacket(false);
#endif

#if defined ( _X360 )
	CL_ProcessXboxVoiceData();
#endif
}
#endif

/*
=====================
Host_UpdateScreen

Refresh the screen
=====================
*/
void Host_UpdateScreen( void )
{
#ifndef DEDICATED 
	if( r_ForceRestore.GetInt() )
	{
		ForceMatSysRestore();
		r_ForceRestore.SetValue(0);
	}

	// Refresh the screen
	SCR_UpdateScreen ();
#endif
}

/*
====================
Host_UpdateSounds

Update sound subsystem and cd audio
====================
*/
void Host_UpdateSounds( void )
{
#if !defined( DEDICATED )
	MDLCACHE_COARSE_LOCK_(g_pMDLCache);
	// update audio
	if ( GetBaseLocalClient().IsActive() )
	{
		S_Update( &s_AudioState );	
	}
	else
	{
		S_Update( NULL );
	}
#endif
}

/*
==============================
Host_Speeds

==============================
*/
#include "perf_detail.h"
#if defined(_WIN32) && !defined(_X360) && !defined(DEDICATED)
#include "perf_detail.inl"
#endif

void CFrameTimer::ResetDeltas()
{
	for ( int i = 0; i < NUM_FRAME_SEGMENTS; i++ )
	{
		deltas[ i ] = 0.0f;
	}
}

void CFrameTimer::MarkFrame()
{
	double frameTime;
	double fps;

	// ConDMsg("%f %f %f\n", time1, time2, time3 );

	float fs_input = (deltas[FRAME_SEGMENT_INPUT])*1000.0;
	float fs_client = (deltas[FRAME_SEGMENT_CLIENT])*1000.0;
	float fs_server = (deltas[FRAME_SEGMENT_SERVER])*1000.0;
	float fs_render = (deltas[FRAME_SEGMENT_RENDER])*1000.0;
	float fs_sound = (deltas[FRAME_SEGMENT_SOUND])*1000.0;
	float fs_cldll = (deltas[FRAME_SEGMENT_CLDLL])*1000.0;
	float fs_exec = (deltas[FRAME_SEGMENT_CMD_EXECUTE])*1000.0;

#if defined( _WIN32 ) && !defined( _X360 ) && !defined( DEDICATED )
	if ( PerfDetail::phase )
	{
		auto &row = PerfDetail::current;
		QueryPerformanceCounter( &row.qpc );
		row.phase = PerfDetail::phase;
		row.frame = host_framecount;
		row.tick = host_tickcount;
		row.client = fs_client;
		row.server = fs_server;
		row.render = fs_render;
		row.join = deltas[FRAME_SEGMENT_SERVER_JOIN] * 1000;
		row.input = fs_input;
		row.cldll = fs_cldll;
		row.sound = fs_sound;
		if ( PerfDetail::rows.Count() < 32768 ) PerfDetail::rows.AddToTail( row );
		row = {};
	}
	// Reuse Source's existing segment timers. Server work can overlap rendering.
	static const bool reportCpu = CommandLine()->FindParm( "-perfcpu" ) != 0;
	if ( reportCpu && !sv.IsDedicated() )
	{
		static double total[NUM_FRAME_SEGMENTS]{};
		static int frames = 0;
		for ( int i = 0; i < NUM_FRAME_SEGMENTS; ++i ) total[i] += deltas[i];
		++frames;
		const bool slow = frametime >= 0.008;
		if ( slow || frames == 120 )
		{
			LARGE_INTEGER qpc;
			QueryPerformanceCounter( &qpc );
			if ( slow )
				Msg( "PERF_CPU_SLOW frame=%d tick=%d qpc=%lld interval_ms=%.4f client_ms=%.4f server_ms=%.4f render_ms=%.4f join_ms=%.4f cldll_ms=%.4f sound_ms=%.4f input_ms=%.4f\n",
					host_framecount, host_tickcount, qpc.QuadPart, frametime * 1000, fs_client, fs_server,
					fs_render, deltas[FRAME_SEGMENT_SERVER_JOIN] * 1000, fs_cldll, fs_sound, fs_input );
			if ( frames == 120 )
			{
				const double scale = 1000.0 / frames;
				Msg( "PERF_CPU frame=%d tick=%d qpc=%lld samples=%d client_ms=%.4f server_ms=%.4f render_ms=%.4f join_ms=%.4f cldll_ms=%.4f sound_ms=%.4f input_ms=%.4f\n",
					host_framecount, host_tickcount, qpc.QuadPart, frames, total[FRAME_SEGMENT_CLIENT] * scale,
					total[FRAME_SEGMENT_SERVER] * scale, total[FRAME_SEGMENT_RENDER] * scale,
					total[FRAME_SEGMENT_SERVER_JOIN] * scale, total[FRAME_SEGMENT_CLDLL] * scale,
					total[FRAME_SEGMENT_SOUND] * scale, total[FRAME_SEGMENT_INPUT] * scale );
				for ( double &value : total ) value = 0;
				frames = 0;
			}
		}
	}
#endif
	m_flLastServerTime = fs_server;

	ResetDeltas();

	frameTime = host_frametime;
	//frameTime /= 1000.0;
	if ( frameTime < 0.0001 )
	{
		fps = 999.0;
	}
	else
	{
		fps = 1.0 / frameTime;
	}

	if (host_speeds.GetInt())
	{
		int ent_count = 0;
		int i;
		static int last_host_tickcount;

		int ticks = host_tickcount - last_host_tickcount;
		last_host_tickcount = host_tickcount;

		// count used entities
		for (i=0 ; i<sv.num_edicts ; i++)
		{
			if (!sv.edicts[i].IsFree())
				ent_count++;
		}

		char sz[ 256 ];
		Q_snprintf( sz, sizeof( sz ),
			"%3i fps -- inp(%3.1f) sv(%3.1f) cl(%3.1f) render(%3.1f) snd(%3.1f) cl_dll(%3.1f) exec(%3.1f) ents(%d) ticks(%d)",
			(int)fps, 
			fs_input, 
			fs_server, 
			fs_client, 
			fs_render, 
			fs_sound, 
			fs_cldll, 
			fs_exec, 
			ent_count, 
			ticks );

#ifndef DEDICATED
		if ( host_speeds.GetInt() >= 2 )
		{
			Con_NPrintf ( 0, sz );
		}
		else
		{
			ConDMsg ( "%s\n", sz );
		}
#endif
	}

}

#define FRAME_TIME_FILTER_TIME 0.5f

void CFrameTimer::ComputeFrameVariability()
{
	m_pFrameTimeHistory[m_nFrameTimeHistoryIndex] = frametime;
	if ( ++m_nFrameTimeHistoryIndex >= FRAME_HISTORY_COUNT )
	{
		m_nFrameTimeHistoryIndex = 0;
	}

	// Compute a low-pass filter of the frame time over the last half-second
	// Count the number of samples that live within the last half-second
	int i = m_nFrameTimeHistoryIndex;
	int nMaxSamples = 0;
	float flTotalTime = 0.0f;
	while( (nMaxSamples < FRAME_HISTORY_COUNT) && (flTotalTime <= FRAME_TIME_FILTER_TIME) )
	{
		if ( --i < 0 )
		{
			i = FRAME_HISTORY_COUNT - 1;
		}		
		if ( m_pFrameTimeHistory[i] == 0.0f )
			break;

		flTotalTime += m_pFrameTimeHistory[i];
		++nMaxSamples;
	}

	if ( nMaxSamples == 0 )
	{
		m_flFPSVariability = 0.0f;
		m_flFPSStdDeviationSeconds = 0.0f;
		return;
	}

	float flExponent = -2.0f / (int)nMaxSamples;

	i = m_nFrameTimeHistoryIndex;
	float flAverageTime = 0.0f;
	float flExpCurveArea = 0.0f;
	int n = 0;
	while( n < nMaxSamples )
	{
		if ( --i < 0 )
		{
			i = FRAME_HISTORY_COUNT - 1;
		}
		flExpCurveArea += exp( flExponent * n );
		flAverageTime += m_pFrameTimeHistory[i] * exp( flExponent * n );
		++n;
	}

	flAverageTime /= flExpCurveArea;

	float flAveFPS = 0.0f;
	if ( flAverageTime != 0.0f )
	{
		flAveFPS = 1.0f / flAverageTime;
	}

	float flCurrentFPS = 0.0f;
	if ( frametime != 0.0f )
	{
		flCurrentFPS = 1.0f / frametime;
	}

	// Now subtract out the current fps to get variability in FPS
	m_flFPSVariability = fabs( flCurrentFPS - flAveFPS );

	// Now compute variance/stddeviation
	double sum = 0.0f;
	int count =0;
	for ( int i = 0; i < FRAME_HISTORY_COUNT; ++i )
	{
		if ( m_pFrameTimeHistory[ i ] == 0.0f )
			continue;

		double ft = MIN( m_pFrameTimeHistory[ i ], 0.25 );

		sum += ft;
		++count;

	}

	if ( count <= 1 )
	{
		return;
	}

	double avg = sum / (double)count;
	double devSquared = 0.0f;
	for ( int i = 0; i < FRAME_HISTORY_COUNT; ++i )
	{
		if ( m_pFrameTimeHistory[ i ] == 0.0f )
			continue;

		double ft = MIN( m_pFrameTimeHistory[ i ], 0.25 );

		double dt = ft - avg;

		devSquared += ( dt * dt );
	}

	double variance = devSquared / (double)( count - 1 );
	m_flFPSStdDeviationSeconds = sqrt( variance );
}

void Host_Speeds()
{
	g_HostTimes.MarkFrame();
#if !defined(DEDICATED)
	g_pClientDemoPlayer->MarkFrame( g_HostTimes.m_flFPSVariability );
#endif
}

//-----------------------------------------------------------------------------
// Purpose: When singlestep == 1, then you must set next == 1 to run to the 
//  next frame.
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool Host_ShouldRun( void )
{
	static int current_tick = -1;

	// See if we are single stepping
	if ( !singlestep.GetInt() )
	{
		return true;
	}

	// Did user set "next" to 1?
	if ( next.GetInt() )
	{
		// Did we finally finish this frame ( Host_ShouldRun is called in 3 spots to pause
		//  three different things ).
		if ( current_tick != (host_tickcount-1) )
		{
			// Okay, time to reset to halt execution again
			next.SetValue( 0 );
			return false;
		}

		// Otherwise, keep running this one frame since we are still finishing this frame
		return true;
	}
	else
	{
		// Remember last frame without "next" being reset ( time is locked )
		current_tick = host_tickcount;
		// Time is locked
		return false;
	}
}

static ConVar mem_periodicdumps( "mem_periodicdumps", "0", 0, "Write periodic memstats dumps every n seconds." );
static double g_flLastPeriodicMemDump = -1.0f;

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
static float g_TimeLastMemTest;
void Host_CheckDumpMemoryStats( void )
{
	if ( mem_test_each_frame.GetBool() )
	{
		if ( !MemTest() )
		{
			DebuggerBreakIfDebugging();
			Error( "Heap is corrupt\n" );
		}
	}
	else if ( mem_test_every_n_seconds.GetInt() > 0 )
	{
		float now = Plat_FloatTime();
		if ( now - g_TimeLastMemTest > mem_test_every_n_seconds.GetInt() )
		{
			g_TimeLastMemTest = now;
			if ( !MemTest() )
			{
				DebuggerBreakIfDebugging();
				Error( "Heap is corrupt\n" );
			}
		}
	}

	if ( mem_periodicdumps.GetFloat() > 0.0f )
	{
		double curtime = Plat_FloatTime();
		if ( curtime - g_flLastPeriodicMemDump > mem_periodicdumps.GetFloat() )
		{
			const char *pTest = sv.GetMapName();
			if ( !pTest || !pTest[0] )
			{
				// possibly at menu
				pTest = "nomap";
			}

			char mapname[ 256 ];
			Q_FileBase( pTest, mapname, sizeof( mapname ) );
#if defined( _MEMTEST )
			MemAlloc_SetStatsExtraInfo( pTest, "" );
#endif
			MemAlloc_DumpStatsFileBase( mapname );
			g_flLastPeriodicMemDump = curtime;
		}
	}


#if defined(_WIN32)
	if ( mem_dumpstats.GetInt() <= 0 )
		return;

	if ( mem_dumpstats.GetInt() == 1 )
		mem_dumpstats.SetValue( 0 ); // reset cvar, dump stats only once

	_CrtMemState state;
	Q_memset( &state, 0, sizeof( state ) );
	_CrtMemCheckpoint( &state );

	unsigned int size = 0;

	for ( int use = 0; use < _MAX_BLOCKS; use++)
	{
		size += state.lSizes[ use ];
	}
	Msg("MEMORY:  Run-time Heap\n------------------------------------\n");

	Msg( "\tHigh water %s\n", Q_pretifymem( state.lHighWaterCount,4 ) );
	Msg( "\tCurrent mem %s\n", Q_pretifymem( size,4 ) );
	Msg("------------------------------------\n");
	int hunk = Hunk_MallocSize();
	Msg("\tAllocated outside hunk:  %s\n", Q_pretifymem( size - hunk ) );
#endif
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void _Host_SetGlobalTime()
{
	// Server
	g_ServerGlobalVariables.realtime			= realtime;
	g_ServerGlobalVariables.framecount			= host_framecount;
	g_ServerGlobalVariables.absoluteframetime	= host_frametime;
	g_ServerGlobalVariables.interval_per_tick	= host_state.interval_per_tick;
	g_ServerGlobalVariables.serverCount			= Host_GetServerCount();

#ifndef DEDICATED
	// Client
	g_ClientGlobalVariables.realtime			= realtime;
	g_ClientGlobalVariables.framecount			= host_framecount;
	g_ClientGlobalVariables.absoluteframetime	= host_frametime;
	g_ClientGlobalVariables.interval_per_tick	= host_state.interval_per_tick;
#endif
}

/*
==================
_Host_RunFrame

Runs all active servers
==================
*/

void _Host_RunFirstFrame()
{
	tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "%s", __FUNCTION__ );

	// init the net console if we haven't yet
	NET_InitPostFork();

	// Run a test script?
	const char *pScriptFilename = CommandLine()->ParmValue( "-testscript" );
	if ( pScriptFilename )
	{
		if ( !GetTestScriptMgr()->StartTestScript( pScriptFilename ) )
		{
			Error( "StartTestScript( %s ) failed.", pScriptFilename );
		}
	}
}

void _Host_RunFrame_Input( float accumulated_extra_samples, bool bFinalTick )
{
	VPROF_BUDGET( "_Host_RunFrame_Input", _T("Input") );

	g_HostTimes.StartFrameSegment( FRAME_SEGMENT_INPUT );

#ifndef DEDICATED
	// Client can process input
	ClientDLL_ProcessInput( );

	g_HostTimes.StartFrameSegment( FRAME_SEGMENT_CMD_EXECUTE );

	// process console commands
	Cbuf_Execute ();

	g_HostTimes.EndFrameSegment( FRAME_SEGMENT_CMD_EXECUTE );

	// Send any current movement commands to server and flush reliable buffer even if not moving yet.
	CL_Move( accumulated_extra_samples, bFinalTick );

#endif

	g_HostTimes.EndFrameSegment( FRAME_SEGMENT_INPUT );
}

void _Host_RunFrame_Server( bool finaltick )
{
	CLIENT_TRACE_ZONE( "Host.LocalSimulation" );
	VPROF_BUDGET( "_Host_RunFrame_Server", VPROF_BUDGETGROUP_GAME );
	VPROF_INCREMENT_COUNTER( "ticks", 1 );
	tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "%s", __FUNCTION__ );

	VPROF_TEST_SPIKE( vprof_server_spike_threshold.GetFloat() );

	// Run the Server frame ( read, run physics, respond )
	g_HostTimes.StartFrameSegment( FRAME_SEGMENT_SERVER );

	SV_Frame ( finaltick );

	g_HostTimes.EndFrameSegment( FRAME_SEGMENT_SERVER );

	// Look for connectionless rcon packets on dedicated servers
	// SV_CheckRcom(); TODO 
}

static CFunctorJob *g_pAsyncServerJob = NULL;

void _Host_RunFrame_Server_Async( int numticks )
{
	tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "%s %d", __FUNCTION__, numticks );

#ifdef VPROF_ENABLED
	if ( vprof_server_thread.GetBool() )
	{
		if ( g_VProfTargetThread != ThreadGetCurrentId() )
		{
			g_VProfTargetThread = ThreadGetCurrentId();
		}
	}
	else
	{
		if ( g_VProfTargetThread == ThreadGetCurrentId() )
		{
			g_VProfTargetThread = g_MainThreadId;
		}
	}
#endif

	// Handle server frame errors
	if ( setjmp ( host_abortserver_queued ) )
		return;

	MDLCACHE_COARSE_LOCK_(g_pMDLCache);
	for ( int tick = 0; tick < numticks; tick++ )
	{ 
		g_ServerGlobalVariables.tickcount = sv.m_nTickCount;
		g_ServerGlobalVariables.simTicksThisFrame = numticks - tick;
		bool bFinalTick = ( tick == (numticks - 1) );
		_Host_RunFrame_Server( bFinalTick );
	}
}


void Host_StartAsyncServer( int nServerTicks )
{
	g_pAsyncServerJob = new CFunctorJob( CreateFunctor( _Host_RunFrame_Server_Async, nServerTicks ), "_Host_RunFrame_Server_Async" );
	if ( IsX360() )
	{
		g_pAsyncServerJob->SetServiceThread( g_nServerThread );
	}
	g_pThreadPool->AddJob( g_pAsyncServerJob );
}

void Host_FinishAsyncServer()
{
	if ( g_pAsyncServerJob )
	{
		VPROF_BUDGET( "WaitForAsyncServer", "AsyncServer" );
		g_HostTimes.StartFrameSegment( FRAME_SEGMENT_SERVER_JOIN );
		if ( Host_IsSinglePlayerGame() )
		{
			// This should change to a YieldWait if the server starts wanting to parallel process. If
			// so, will need some route for the server to queue up work it wants to execute outside
			// its frame, otherwise some of it would be performed during the yield. Right now
			// need to wait for server so we don't stall on queued AI operations (toml 7/3/2007)
			g_pAsyncServerJob->ExecuteAndRelease();
		}
		else
		{
			g_pAsyncServerJob->WaitForFinishAndRelease();
		}
		g_HostTimes.EndFrameSegment( FRAME_SEGMENT_SERVER_JOIN );
		g_pAsyncServerJob = NULL;
		SV_FrameExecuteThreadDeferred();
	}
}


void _Host_RunFrame_Client( bool framefinished )
{
	CLIENT_TRACE_ZONE( "Host.Client" );
#ifndef DEDICATED
	VPROF( "_Host_RunFrame_Client" );
	tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "%s %d", __FUNCTION__, framefinished );

	g_HostTimes.StartFrameSegment( FRAME_SEGMENT_CLIENT );

	// Get any current state update from server, etc.
	CL_ReadPackets( framefinished );

#if defined( VOICE_OVER_IP )
	// Send any enqueued voice data to the server
	CL_ProcessVoiceData();
#endif // VOICE_OVER_IP

	GetBaseLocalClient().CheckUpdatingSteamResources();
	GetBaseLocalClient().CheckFileCRCsWithServer();

	// Resend connection request if needed.
	GetBaseLocalClient().RunFrame();

	if ( CL_IsHL2Demo() || CL_IsPortalDemo() ) // don't need sv.IsDedicated() because ded servers don't run this
	{
		void CL_DemoCheckGameUIRevealTime();
		CL_DemoCheckGameUIRevealTime();
	}

	Steam3Client().RunFrame();

#if defined( _DEBUG )
	// Debug!!! FireGameEvent
	g_GameEventManager.VerifyListenerList();
#endif

	g_HostTimes.EndFrameSegment( FRAME_SEGMENT_CLIENT );

	// This takes 1 usec, so it's pretty cheap...
	CL_SetPagedPoolInfo();
#endif
}

//-----------------------------------------------------------------------------
// Purpose: Used to set limits on certain convars in multiplayer/sv_cheats mode.
// Returns true if it was called recursively and it early-outed.
//-----------------------------------------------------------------------------
bool CheckVarRange_Generic( ConVar *pVar, int minVal, int maxVal )
{
	// Don't reenter (resetting the variable when we're checking the range might cause us to reenter here).
	static bool bInFunction = false;
	if ( bInFunction )	
		return true;
	bInFunction = true;

	if ( !CanCheat() && !Host_IsSinglePlayerGame() )
	{
		int clampedValue = clamp( pVar->GetInt(), minVal, maxVal );
		if ( clampedValue != pVar->GetInt() )
		{
			Warning( "sv_cheats=0 prevented changing %s outside of the range [0,2] (was %d).\n", pVar->GetName(), pVar->GetInt() );
			pVar->SetValue( clampedValue );
		}
	}

	bInFunction = false;
	return false;
}


void CheckSpecialCheatVars()
{
	static ConVar *mat_picmip = NULL;
	if ( !mat_picmip )
		mat_picmip = g_pCVar->FindVar( "mat_picmip" );

	// In multiplayer, don't allow them to set mat_picmip > 2.	
	if ( mat_picmip )
		CheckVarRange_Generic( mat_picmip, -10, 2 );
	
	CheckVarRange_r_rootlod();
	CheckVarRange_r_lod();
}


void _Host_RunFrame_Render()
{
	CLIENT_TRACE_ZONE( "Host.Render" );
#ifndef DEDICATED
	VPROF( "_Host_RunFrame_Render" );
	tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "_Host_RunFrame_Render" );

	CheckSpecialCheatVars();

	int nOrgNoRendering = mat_norendering.GetInt();

	if ( cl_takesnapshot )
	{
		// turn off no-rendering mode, if taking screenshot
		mat_norendering.SetValue( 0 );
	}

	// update video if not running in background
	g_HostTimes.StartFrameSegment( FRAME_SEGMENT_RENDER );

	CL_LatchInterpolationAmount();

	{
		VPROF( "_Host_RunFrame_Render - UpdateScreen" );
		tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "_Host_RunFrame_Render - UpdateScreen" );
		Host_UpdateScreen();
	}
	{
		VPROF( "_Host_RunFrame_Render - CL_DecayLights" );
		tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "_Host_RunFrame_Render - CL_DecayLights" );
		CL_DecayLights ();
	}

	g_HostTimes.EndFrameSegment( FRAME_SEGMENT_RENDER );

	saverestore->OnFrameRendered();

#ifdef USE_SDL
	if ( g_pLauncherMgr )
	{
		g_pLauncherMgr->OnFrameRendered();
	}
#endif

	mat_norendering.SetValue( nOrgNoRendering );
#endif
}

void CL_FindInterpolatedAddAngle( float t, float& frac, AddAngle **prev, AddAngle **next )
{
#ifndef DEDICATED
	int c = GetLocalClient().addangle.Count();

	*prev = NULL;
	*next = NULL;

	AddAngle *pentry = NULL;
	for ( int i = 0; i < c; i++ )
	{
		AddAngle *entry = &GetLocalClient().addangle[ i ];

		*next = entry;

		// Time is earlier
		if ( t < entry->starttime )
		{
			if ( i == 0 )
			{
				*prev = *next;
				frac = 0.0f;
				return;
			}

			// Avoid div by zero
			if ( entry->starttime == pentry->starttime )
			{
				frac = 0.0f;
				return;
			}

			// Time spans the two entries
			frac = ( t - pentry->starttime ) / ( entry->starttime - pentry->starttime );
			frac = clamp( frac, 0.0f, 1.0f );
			return;
		}

		*prev = *next;
		pentry = entry;
	}
#endif
}

void CL_DiscardOldAddAngleEntries( float t )
{
#ifndef DEDICATED
	float killtime = t - host_state.interval_per_tick - 0.1f;

	for ( int i = 0; i < GetLocalClient().addangle.Count(); i++ )
	{
		AddAngle *p = &GetLocalClient().addangle[ i ];
		if ( p->starttime <= killtime )
		{
			GetLocalClient().addangle.Remove( i );
			--i;
		}
	}

	// It's safe to reset the master counter once all the entries decay
	if ( GetLocalClient().addangle.Count() == 0 )
	{
		GetLocalClient().prevaddangletotal = GetLocalClient().addangletotal = 0.0f;
	}
#endif
}

#ifndef DEDICATED
void CL_ApplyAddAngle()
{
	tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "%s", __FUNCTION__ );

	FOR_EACH_VALID_SPLITSCREEN_PLAYER( hh )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( hh );
		float curtime = GetBaseLocalClient().GetTime() - host_state.interval_per_tick;

		AddAngle *prev = NULL, *next = NULL;
		float frac = 0.0f;

		float addangletotal = 0.0f;

		CL_FindInterpolatedAddAngle( curtime, frac, &prev, &next );

		if ( prev && next )
		{
			addangletotal = prev->total + frac * ( next->total - prev->total );
		}
		else
		{ 
			addangletotal = GetLocalClient().prevaddangletotal;
		}

		float amove = addangletotal - GetLocalClient().prevaddangletotal;

		// Update view angles
		GetLocalClient().viewangles[ 1 ] += amove;
		// Update client .dll view of angles
		g_pClientSidePrediction->SetLocalViewAngles( GetLocalClient().viewangles );

		// Remember last total
		GetLocalClient().prevaddangletotal = addangletotal;

		CL_DiscardOldAddAngleEntries( curtime );
	}
}
#endif

CJob *g_pSoundJob;
bool g_bAllowThreadedSound;

void _Host_RunFrame_Sound()
{
#ifndef DEDICATED

	if ( g_pSoundJob )
	{
		return;
	}

	VPROF_BUDGET( "_Host_RunFrame_Sound", VPROF_BUDGETGROUP_OTHER_SOUND );

	g_HostTimes.StartFrameSegment( FRAME_SEGMENT_SOUND );

	if ( !host_threaded_sound.GetBool() || !g_bAllowThreadedSound )
	{
		Host_UpdateSounds();
	}

	g_HostTimes.EndFrameSegment( FRAME_SEGMENT_SOUND );
#endif
}

void Host_BeginThreadedSound()
{
	tmZoneFiltered( TELEMETRY_LEVEL0, 50, TMZF_NONE, "%s", __FUNCTION__ );

#ifndef DEDICATED
	if ( !host_threaded_sound.GetBool() || !g_bAllowThreadedSound )
	{
		return;
	}

	g_pSoundJob = new CFunctorJob( CreateFunctor( Host_UpdateSounds ), "Host_UpdateSounds" );

	IThreadPool *pSoundThreadPool;
#ifdef _X360
	pSoundThreadPool = g_pAlternateThreadPool;
#else
	pSoundThreadPool = g_pThreadPool;
#endif
	if ( IsX360() )
	{
		g_pSoundJob->SetServiceThread( g_nServerThread );
	}
	pSoundThreadPool->AddJob( g_pSoundJob );
#endif
}

void Host_EndThreadedSound()
{
	if ( !g_pSoundJob )
	{
		return;
	}

	VPROF_BUDGET( "_Host_RunFrame_Sound", VPROF_BUDGETGROUP_OTHER_SOUND );
	g_pSoundJob->WaitForFinishAndRelease();
	g_pSoundJob = NULL;
}

float SV_GetSoundDuration( const char *pSample );
#ifndef DEDICATED
float AudioSource_GetSoundDuration( CSfxTable *pSfx );
#endif

float Host_GetSoundDuration( const char *pSample )
{
#ifndef DEDICATED
	// bug 27822 (crash when leaving 360 credits map)
	// If we don't check connected here, then client can be partially through disconnecting (stringtable dictionary wiped, etc)
	//  but still have the m_pStringTableDictionary pointer hanging around and then the server, on another thread,
	//  calls through this case and tries to read the memory and crashes...
	CClientState &cl = GetBaseLocalClient();

	if ( cl.IsConnected() )
	{
		int index = cl.LookupSoundIndex( pSample );
		if ( index >= 0 )
		{
			return AudioSource_GetSoundDuration( cl.GetSound( index ) );
		}
	}
#endif
	return SV_GetSoundDuration( pSample );
}

CON_COMMAND( host_runofftime, "Run off some time without rendering/updating sounds\n" )
{
	if ( args.ArgC() != 2 )
	{
		ConMsg( "Usage:  host_runofftime <seconds>\n" );
		return;
	}

	if ( !sv.IsActive() )
	{
		ConMsg( "host_runofftime:  must be running a server\n" );
		return;
	}

	if ( sv.IsMultiplayer() )
	{
		ConMsg( "host_runofftime:  only valid in single player\n" );
		return;
	}

	float advanceTime = atof( args[1] );
	if ( advanceTime <= 0.0f )
		return;

	// 15 minutes is a _long_ time!!!
	if ( advanceTime > 15.0f * 60.0f )
	{
		ConMsg( "host_runofftime would run off %.2f minutes!!! ignoring\n",
			advanceTime / 60.0f );
		return;
	}

	ConMsg( "Skipping ahead for %f seconds\n", advanceTime );

	SCR_UpdateScreen();
	SCR_UpdateScreen ();
}

#if !defined( _X360 )
S_API int SteamGameServer_GetIPCCallCount();
#else
S_API int SteamGameServer_GetIPCCallCount() { return 0; }
#endif
void Host_ShowIPCCallCount()
{
	// If set to 0 then get out.
	if ( host_ShowIPCCallCount.GetInt() == 0 )
		return;
	
	static float s_flLastTime = 0;
	static int s_nLastTick = host_tickcount;
	static int s_nLastFrame = host_framecount;
	
	// Figure out how often they want to update.
	double flInterval = 0;
	if ( host_ShowIPCCallCount.GetFloat() > 0 )
	{
		flInterval = 1.0f / host_ShowIPCCallCount.GetFloat();
	}
	
	// This is called every frame so increment the frame counter.
	double flCurTime = Plat_FloatTime();
	if ( flCurTime - s_flLastTime >= flInterval )
	{
		uint32 callCount;
		ISteamClient *pSteamClient = SteamClient();
		if ( pSteamClient )
		{
			callCount = pSteamClient->GetIPCCallCount();
		}
		else
		{
			// Ok, we're a dedicated server and we need to use this to get it.
			callCount = (uint32)SteamGameServer_GetIPCCallCount();
		}

		// Avoid a divide by zero.
		int frameCount = host_framecount - s_nLastFrame;
		int tickCount = host_tickcount - s_nLastTick;
		if ( frameCount == 0 || tickCount == 0 )
			return;
			
		Msg( "host_ShowIPCCallCount: %d IPC calls in the past [%d frames, %d ticks]  Avg: [%.2f/frame, %.2f/tick]\n", 
			callCount, frameCount, tickCount, (float)callCount / frameCount, (float)callCount / tickCount );
			
		s_flLastTime = flCurTime;
		s_nLastTick = host_tickcount;
		s_nLastFrame = host_framecount;
	}
}

void Host_SetClientInSimulation( bool bInSimulation )
{
#ifndef DEDICATED
	GetBaseLocalClient().insimulation = bInSimulation;

	// Compute absolute/render time stamp
	g_ClientGlobalVariables.curtime = GetBaseLocalClient().GetTime();
	g_ClientGlobalVariables.frametime = GetBaseLocalClient().GetFrameTime();
#endif
}

static ConVar host_Sleep( "host_sleep", "0", FCVAR_CHEAT, "Force the host to sleep a certain number of milliseconds each frame." );
extern ConVar sv_alternateticks;
#define LOG_FRAME_OUTPUT 0

void _Host_RunFrame (float time)
{
	MDLCACHE_COARSE_LOCK_(g_pMDLCache);
	static float host_remainder = 0.0f;
	float prevremainder;
	bool shouldrender;

#if !defined( NO_STEAM )
	// For the moment, run the frame updates here -- JDW
	workshop->RunFrame();
#endif // !NO_STEAM

#ifndef DEDICATED
	CClientState &cl = GetBaseLocalClient();
#endif

#if defined( RAD_TELEMETRY_ENABLED )
	if( g_Telemetry.DemoTickEnd == ( uint32 )-1 )
	{
		Cbuf_AddText( Cbuf_GetCurrentPlayer(), "quit\n" );
	}
#endif

	int numticks;
	{
		// Profile scope specific to the top of this function, protect from setjmp() problems
		VPROF( "_Host_RunFrame_Upto_MarkFrame" );

		if ( host_checkheap )
		{
#if defined(_WIN32)
			if ( _heapchk() != _HEAPOK )
			{
				Sys_Error( "_Host_RunFrame (top):  _heapchk() != _HEAPOK\n" );
			}
#endif
		}

		static double timeLastMemCompact;
		if ( mem_incremental_compact_rate.GetFloat() > 0 )
		{
			double curTime = Plat_FloatTime();
			if ( curTime - timeLastMemCompact > (double)mem_incremental_compact_rate.GetFloat() )
			{
				timeLastMemCompact = curTime;
				MemAlloc_CompactIncremental();
			}
		}

		// When playing back a VCR file, don't do host_sleep. That way, if it was recorded with
		// host_sleep on, it'll play back way Faster.
		if ( host_Sleep.GetInt() && VCRGetMode() != VCR_Playback )
		{
			Sys_Sleep( host_Sleep.GetInt() );
		}

		// Slow down the playback?	
		if ( g_iVCRPlaybackSleepInterval )
		{
			Sys_Sleep( g_iVCRPlaybackSleepInterval );
		}

		MapReslistGenerator().RunFrame();

		static int lastrunoffsecond = -1;

		if ( setjmp ( host_enddemo ) )
			return;			// demo finished.

		// decide the simulation time
		Host_AccumulateTime ( time );
		_Host_SetGlobalTime();

		shouldrender = !sv.IsDedicated();

		// FIXME:  Could track remainder as fractional ticks instead of msec
		prevremainder = host_remainder;
		if ( prevremainder < 0 )
			prevremainder = 0;

	#if !defined(DEDICATED)
		if ( !demoplayer->IsPlaybackPaused() )
	#endif
		{
			host_remainder += host_frametime;
		}

		numticks = 0;	// how many ticks we will simulate this frame
		if ( host_remainder >= host_state.interval_per_tick )
		{
			numticks = (int)( (host_remainder / host_state.interval_per_tick ) );

			// round to nearest even ending tick in alternate ticks mode so the last
			// tick is always simulated prior to updating the network data
			// NOTE: alternate ticks only applies in SP!!!
			if ( Host_IsSinglePlayerGame() &&
				sv_alternateticks.GetBool() )
			{
				int startTick = g_ServerGlobalVariables.tickcount;
				int endTick = startTick + numticks;
				endTick = AlignValue( endTick, 2 );
				numticks = endTick - startTick;
			}

			host_remainder -= numticks * host_state.interval_per_tick;
		}


		g_pMDLCache->MarkFrame();
	}

	{
		// Profile scope, protect from setjmp() problems
		VPROF( "_Host_RunFrame" );
		tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "_Host_RunFrame" );

		g_HostTimes.StartFrameSegment( FRAME_SEGMENT_CMD_EXECUTE );

		// process console commands
		Cbuf_Execute ();

		// Process first host frame differently
		static bool bFirstFrame = true;
		if ( bFirstFrame )
		{
			bFirstFrame = false;
			_Host_RunFirstFrame();
		}

		// initialize networking for dedicated server after commandline & autoexec.cfg have been parsed
		if ( NET_IsDedicated() && !NET_IsMultiplayer() )
			NET_SetMutiplayer( true );

		g_HostTimes.EndFrameSegment( FRAME_SEGMENT_CMD_EXECUTE );

		// Msg( "Running %i ticks (%f remainder) for frametime %f total %f tick %f delta %f\n", numticks, remainder, host_frametime, host_time );
		g_ServerGlobalVariables.interpolation_amount = 0.0f;
#ifndef DEDICATED
		g_ClientGlobalVariables.interpolation_amount = 0.0f;

		cl.insimulation = true;
#endif

		host_frameticks = numticks;
		host_currentframetick = 0;

#if !defined( DEDICATED )
		// This is to make the tool do both sim + rendering on the initial frame
		// cl.IsActive changes in the loop below, as does scr_nextdrawtick
		// We're just caching off the state here so that we have a consistent return value
		// for enginetool->IsInGame the entire frame
		g_pEngineToolInternal->SetIsInGame( cl.IsActive() && ( scr_nextdrawtick == 0 ) );
#endif
// threaded path only supported in listen server
#ifndef DEDICATED
		if ( !IsEngineThreaded() )
#endif
		{
#ifndef DEDICATED
			if ( g_ClientDLL )
			{
				g_ClientDLL->IN_SetSampleTime(host_frametime);
			}
			g_ClientGlobalVariables.simTicksThisFrame = 1;
#endif
#ifndef DEDICATED
			cl.m_tickRemainder = host_remainder;
			cl.SetFrameTime( host_frametime );
#endif
			g_ServerGlobalVariables.simTicksThisFrame = 1;
			for ( int tick = 0; tick < numticks; tick++ )
			{ 
				// Emit an ETW event every simulation frame.
				ETWSimFrameMark( sv.IsDedicated() );

				// process any asynchronous network traffic (TCP), set net_time
				NET_RunFrame(  Plat_FloatTime() );

				// Only send updates on final tick so we don't re-encode network data multiple times per frame unnecessarily
				bool bFinalTick = ( tick == (numticks - 1) );

				// initialize networking for dedicated server after commandline & autoexec.cfg have been parsed
				if ( NET_IsDedicated() && !NET_IsMultiplayer() )
					NET_SetMutiplayer( true );

				g_ServerGlobalVariables.tickcount = sv.m_nTickCount;
				// NOTE:  Do we want do this at start or end of this loop?
				++host_tickcount;
				++host_currentframetick;
#ifndef DEDICATED
				g_ClientGlobalVariables.tickcount = cl.GetClientTickCount();

				// Make sure state is correct
				CL_CheckClientState();
#endif
				//-------------------
				// input processing
				//-------------------
				_Host_RunFrame_Input( prevremainder, bFinalTick );
				prevremainder = 0;
				//-------------------
				//
				// server operations
				//
				//-------------------

				_Host_RunFrame_Server( bFinalTick );

				// Additional networking ops for SPLITPACKET stuff (99.9% of the time this will be an empty list of work)
				NET_SendQueuedPackets();
				//-------------------
				//
				// client operations
				//
				//-------------------
#ifndef DEDICATED
				if ( !sv.IsDedicated() )
				{
					_Host_RunFrame_Client( bFinalTick );
				}

				toolframework->Think( bFinalTick );
#endif
			}
			// run HLTV if active
			if ( hltv )
			{
				tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "hltv->RunFrame()" );
				hltv->RunFrame();
			}

			if ( hltvtest )
			{
				tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "hltvtest->RunFrame()" );
				hltvtest->RunFrame();
			}

#ifndef DEDICATED
			// This is a hack to let timedemo pull messages from the queue faster than every 15 msec
			// Also when demoplayer is skipping packets to a certain tick we should process the queue
			// as quickly as we can.
			if ( numticks == 0 && ( demoplayer->IsPlayingTimeDemo() || demoplayer->IsSkipping() ) )
			{
				_Host_RunFrame_Client( true );
			}
			if ( !sv.IsDedicated() )
			{
				tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "Host_SetClientInSimulation" );

				// This causes cl.gettime() to return the true clock being used for rendering (tickcount * rate + remainder)
				Host_SetClientInSimulation( false );
				// Now allow for interpolation on client
				g_ClientGlobalVariables.interpolation_amount = ( cl.m_tickRemainder / host_state.interval_per_tick );

				//-------------------
				// Run prediction if it hasn't been run yet
				//-------------------
				// If we haven't predicted/simulated the player (multiplayer with prediction enabled and
				//  not a listen server with zero frame lag, then go ahead and predict now
				CL_RunPrediction( PREDICTION_NORMAL );

				CL_ApplyAddAngle();

				// The mouse is always simulated for the current frame's time
				// This makes updates smooth in every case
				// continuous controllers affecting the view are also simulated this way
				// but they have a cap applied by IN_SetSampleTime() so they are not also
				// simulated during input gathering
				CL_ExtraMouseUpdate( g_ClientGlobalVariables.frametime );
			}
#endif
#if LOG_FRAME_OUTPUT
			if ( !cl.IsPaused() || !sv.IsPaused() )
			{
				Msg("=============SIM: CLIENT %5d + %d, SERVER %5d + %d\t REM: %.2f\n", cl.GetClientTickCount(), numticks, sv.m_nTickCount, numticks, host_remainder*1000.0f );
			}
#endif
		}
#ifndef DEDICATED
		else
		{
			static int numticks_last_frame = 0;
			static float host_remainder_last_frame = 0, prev_remainder_last_frame = 0, last_frame_time = 0;

			int clientticks;
			int serverticks;

			clientticks = numticks_last_frame;
			cl.m_tickRemainder = host_remainder_last_frame;
			cl.SetFrameTime( last_frame_time );
			if ( g_ClientDLL )
			{
				g_ClientDLL->IN_SetSampleTime(last_frame_time);
			}

			last_frame_time = host_frametime;

			serverticks = numticks;
			g_ClientGlobalVariables.simTicksThisFrame = clientticks;
			g_ServerGlobalVariables.simTicksThisFrame = serverticks;
			g_ServerGlobalVariables.tickcount = sv.m_nTickCount;

			// THREADED: Run Client
			// -------------------
			for ( int tick = 0; tick < clientticks; tick++ )
			{ 
				// process any asynchronous network traffic (TCP), set net_time
				NET_RunFrame(  Plat_FloatTime() );

				// Only send updates on final tick so we don't re-encode network data multiple times per frame unnecessarily
				bool bFinalTick = ( tick == (clientticks - 1) );

				// initialize networking for dedicated server after commandline & autoexec.cfg have been parsed
				if ( NET_IsDedicated() && !NET_IsMultiplayer() )
					NET_SetMutiplayer( true );
				g_ClientGlobalVariables.tickcount = cl.GetClientTickCount();

				// Make sure state is correct
				CL_CheckClientState();
				// Additional networking ops for SPLITPACKET stuff (99.9% of the time this will be an empty list of work)
				NET_SendQueuedPackets();
				//-------------------
				//
				// client operations
				//
				//-------------------
				if ( !sv.IsDedicated() )
				{
					_Host_RunFrame_Client( bFinalTick );
				}
				toolframework->Think( bFinalTick );
			}
			// This is a hack to let timedemo pull messages from the queue faster than every 15 msec
			// Also when demoplayer is skipping packets to a certain tick we should process the queue
			// as quickly as we can.
			if ( clientticks == 0 && ( demoplayer->IsPlayingTimeDemo() || demoplayer->IsSkipping() ) )
			{
				_Host_RunFrame_Client( true );
			}

			// This causes cl.gettime() to return the true clock being used for rendering (tickcount * rate + remainder)
			Host_SetClientInSimulation( false );
			// Now allow for interpolation on client
			g_ClientGlobalVariables.interpolation_amount = ( cl.m_tickRemainder / host_state.interval_per_tick );

			//-------------------
			// Run prediction if it hasn't been run yet
			//-------------------
			// If we haven't predicted/simulated the player (multiplayer with prediction enabled and
			//  not a listen server with zero frame lag, then go ahead and predict now
			CL_RunPrediction( PREDICTION_NORMAL );

			CL_ApplyAddAngle();

			Host_SetClientInSimulation( true );

			// THREADED: Run Input
			// -------------------
			int saveTick = g_ClientGlobalVariables.tickcount;

			for ( int tick = 0; tick < serverticks; tick++ )
			{
				// NOTE:  Do we want do this at start or end of this loop?
				++host_tickcount;
				++host_currentframetick;
				g_ClientGlobalVariables.tickcount = host_tickcount;
				bool bFinalTick = tick==(serverticks-1) ? true : false;
				_Host_RunFrame_Input( prevremainder, bFinalTick );
				prevremainder = 0;
				// process any asynchronous network traffic (TCP), set net_time
				NET_RunFrame(  Plat_FloatTime() );
			}

			Host_SetClientInSimulation( false );

			// The mouse is always simulated for the current frame's time
			// This makes updates smooth in every case
			// continuous controllers affecting the view are also simulated this way
			// but they have a cap applied by IN_SetSampleTime() so they are not also
			// simulated during input gathering
			CL_ExtraMouseUpdate( g_ClientGlobalVariables.frametime );

			g_ClientGlobalVariables.tickcount = saveTick;
			numticks_last_frame = numticks;
			host_remainder_last_frame = host_remainder;

			// THREADED: Run Server
			// -------------------
			// set net_time once before running the server
			NET_SetTime( Plat_FloatTime() );
			Host_StartAsyncServer( serverticks );
#if LOG_FRAME_OUTPUT
			if ( !cl.IsPaused() || !sv.IsPaused() )
			{
				Msg("=============SIM: CLIENT %5d + %d, SERVER %5d + %d\t REM: %.2f\n", cl.GetClientTickCount(), clientticks, sv.m_nTickCount, serverticks, host_remainder*1000.0f );
			}
#endif
		}
#endif	// DEDICATED


		g_Log.RunFrame();

		if ( shouldrender )
		{
#if LOG_FRAME_OUTPUT
			if ( !cl.IsPaused() || !sv.IsPaused() )
			{
				static float lastFrameTime = 0;
				float frametime = g_ClientGlobalVariables.curtime - lastFrameTime;
				Msg("RENDER AT: %6.4f: %.2fms [%.2fms implicit] frametime\n", 
					g_ClientGlobalVariables.curtime, g_ClientGlobalVariables.frametime*1000.0f, frametime * 1000.0f);
				lastFrameTime = g_ClientGlobalVariables.curtime;
			}
#endif

			//-------------------
			// rendering
			//-------------------
			_Host_RunFrame_Render();

			//-------------------
			// sound
			//-------------------
			_Host_RunFrame_Sound();

			if ( g_bVCRSingleStep )
			{
				VCR_EnterPausedState();
			}
		}

		//-------------------
		// simulation
		//-------------------
		g_HostTimes.MarkSwapTime( );
#ifndef DEDICATED
		if ( !sv.IsDedicated() )
		{
			VPROF( "_Host_RunFrame - ClientDLL_Update" );
			tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "_Host_RunFrame - ClientDLL_Update" );

			// Client-side simulation
			g_HostTimes.StartFrameSegment( FRAME_SEGMENT_CLDLL );

			ClientDLL_Update();

			g_HostTimes.EndFrameSegment( FRAME_SEGMENT_CLDLL );
		}
#endif

		Host_FinishAsyncServer();
		Host_EndThreadedSound();
		if ( g_bAsyncServerHadError )
		{
			Host_Disconnect(true);
			g_bAsyncServerHadError = false;
		}

		//-------------------
		// time
		//-------------------

		Host_Speeds();

		Host_UpdateMapList();

		host_framecount++;
#if !defined(DEDICATED)
		if ( !demoplayer->IsPlaybackPaused() )
		{
			host_time = host_tickcount * host_state.interval_per_tick + cl.m_tickRemainder;
		}
#endif
		Host_PostFrameRate( host_frametime );

		if ( host_checkheap )
		{
#ifdef _WIN32
			if ( _heapchk() != _HEAPOK )
			{
				Sys_Error( "_Host_RunFrame (bottom):  _heapchk() != _HEAPOK\n" );
			}
#endif
		}

		Host_CheckDumpMemoryStats();

		GetTestScriptMgr()->CheckPoint( "frame_end" );
	} // Profile scope, protect from setjmp() problems

	Host_ShowIPCCallCount();

#if defined( _X360 ) && defined( _DEMO )
	Host_CheckDemoTimeout( false );
#endif
}
/*
==============================
Host_Frame

==============================
*/
void Host_RunFrame( float time )
{
	CLIENT_TRACE_FRAME();
	CLIENT_TRACE_ZONE( "Host.Frame" );
	static  double	timetotal = 0;
	static  int		timecount = 0;
	static	double  timestart = 0;

#ifndef DEDICATED
	if ( !scr_drawloading && sv.IsActive() && GetBaseLocalClient().IsActive() && !sv.m_bLoadgame)
	{
		switch ( host_thread_mode.GetInt() )
		{
		case HTM_DISABLED:	g_bThreadedEngine = false;									break;
		case HTM_DEFAULT:	g_bThreadedEngine = ( g_pThreadPool->NumThreads() > 0 );	break;
		case HTM_FORCED:	g_bThreadedEngine = true;									break;
		}
	}
	else
#endif
	{
		g_bThreadedEngine = false;
	}

	if ( !host_profile.GetBool() )
	{
		_Host_RunFrame( time );
		return;
	}

	double	time1 = Sys_FloatTime();

	_Host_RunFrame( time );

	double	time2 = Sys_FloatTime();

	timetotal += time2 - time1; // time in seconds
	timecount++;

	if (timecount < 1000)
		return;

	float fps = 1000/(time2 - timestart);

	ConMsg ("host_profile : %i clients, %.1f msec, %.1f fps\n",  
		sv.GetNumClients(),  timetotal, fps );

	timecount = 0;
	timetotal = 0;
	timestart = time2;
}

//-----------------------------------------------------------------------------
// If the user passed -lv on the command-line, they want low violence mode.
//-----------------------------------------------------------------------------
bool IsLowViolence_CommandLine()
{
#if defined( _LOWVIOLENCE )
	// a low violence build can not be-undone
	return true;
#endif

	return ( CommandLine()->FindParm( "-lv" ) != 0 );
}

#ifndef DEDICATED
//-----------------------------------------------------------------------------
// A more secure means of enforcing low violence.
//-----------------------------------------------------------------------------
bool IsLowViolence_Secure()
{
#ifndef _X360
	if ( IsPC() && Steam3Client().SteamApps() )
	{
		// let Steam determine current violence settings 		
		return Steam3Client().SteamApps()->BIsLowViolence();
	}
#endif

	if ( IsX360() )
	{
#if defined( _LOWVIOLENCE )
		// a low violence build can not be-undone
		return true;
#endif
		// Users can opt into low violence mode on the command-line.
		if ( IsLowViolence_CommandLine() )
		{
			return true;
		}
	}
		
	return false;
}


//-----------------------------------------------------------------------------
// If "User Token 2" exists in HKEY_CURRENT_USER/Software/Valve/Half-Life/Settings
// then we disable gore. Obviously not very secure.
//-----------------------------------------------------------------------------
bool IsLowViolence_Registry()
{
	if ( IsX360() )
	{
#if defined( _LOWVIOLENCE )
		// a low violence build can not be-undone
		return true;
#endif
		// Users can opt into low violence mode on the command-line.
		if ( IsLowViolence_CommandLine() )
		{
			return true;
		}
	}

	char szSubKey[128];
	int nBufferLen;
	char szBuffer[128];
	bool bReducedGore = false;

	memset( szBuffer, 0, 128 );

	char const *appname = "Source";
	Q_snprintf(szSubKey, sizeof( szSubKey ), "Software\\Valve\\%s\\Settings", appname );

	nBufferLen = 127;
	Q_strncpy( szBuffer, "", sizeof( szBuffer ) );

	Sys_GetRegKeyValue( szSubKey, "User Token 2", szBuffer,	nBufferLen, szBuffer );

	// Gore reduction active?
	bReducedGore = ( Q_strlen( szBuffer ) > 0 ) ? true : false;
	if ( !bReducedGore )
	{
		Sys_GetRegKeyValue( szSubKey, "User Token 3", szBuffer, nBufferLen, szBuffer );

		bReducedGore = ( Q_strlen( szBuffer ) > 0 ) ? true : false;
	}

	char gamedir[MAX_OSPATH];
	Q_FileBase( com_gamedir, gamedir, sizeof( gamedir ) );

	// also check mod specific directories for LV changes
	Q_snprintf(szSubKey, sizeof( szSubKey ), "Software\\Valve\\%s\\%s\\Settings", appname, gamedir );

	nBufferLen = 127;
	Q_strncpy( szBuffer, "", sizeof( szBuffer ) );

	Sys_GetRegKeyValue( szSubKey, "User Token 2", szBuffer,	nBufferLen, szBuffer );
	if ( Q_strlen( szBuffer ) > 0 )
	{
		bReducedGore = true;
	}

	Sys_GetRegKeyValue( szSubKey, "User Token 3", szBuffer,	nBufferLen, szBuffer );
	if ( Q_strlen( szBuffer ) > 0 )
	{
		bReducedGore = true;
	}
	
	return bReducedGore;
}
#endif

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
void Host_CheckGore( void )
{
	bool bLowViolenceRegistry = false;
	bool bLowViolenceSecure = false;
	bool bLowViolenceCommandLine = IsLowViolence_CommandLine();

#ifndef DEDICATED
	//
	// First check the old method of enabling low violence via the registry.
	//
#ifdef WIN32
	bLowViolenceRegistry = IsLowViolence_Registry();
#endif
	//
	// Next check the new method of enabling low violence based on country of purchase
	// and other means that are inaccessible by the user.
	//
	bLowViolenceSecure = IsLowViolence_Secure();
#endif

	//
	// If either method says "yes" to low violence, we're in low violence mode.
	//
	if ( bLowViolenceRegistry || bLowViolenceSecure || bLowViolenceCommandLine )
	{
		g_bLowViolence = true;
		
		violence_hblood.SetValue( 0 );
		violence_hgibs.SetValue( 0 );
		violence_ablood.SetValue( 0 );
		violence_agibs.SetValue( 0 );
	}
	else
	{
		g_bLowViolence = false;
	}

	// Set kv conditional
	KeyValuesSystem()->SetKeyValuesExpressionSymbol( "LOWVIOLENCE", g_bLowViolence );
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void Host_InitProcessor( void )
{
	const CPUInformation& pi = *GetCPUInformation();

	// Compute Frequency in Mhz: 
	char* szFrequencyDenomination = "Mhz";
	double fFrequency = pi.m_Speed / 1000000.0;

	// Adjust to Ghz if nessecary:
	if( fFrequency > 1000.0 )
	{
		fFrequency /= 1000.0;
		szFrequencyDenomination = "Ghz";
	}

	char szFeatureString[256];
	Q_strncpy( szFeatureString, pi.m_szProcessorID, sizeof( szFeatureString ) );
	Q_strncat( szFeatureString, " ", sizeof( szFeatureString ), COPY_ALL_CHARACTERS );

	if( pi.m_bSSE )
	{
		if( MathLib_SSEEnabled() ) Q_strncat(szFeatureString, "SSE ", sizeof( szFeatureString ), COPY_ALL_CHARACTERS );
		else					   Q_strncat(szFeatureString, "(SSE) ", sizeof( szFeatureString ), COPY_ALL_CHARACTERS );
	}

	if( pi.m_bSSE2 )
	{
		if( MathLib_SSE2Enabled() ) Q_strncat(szFeatureString, "SSE2 ", sizeof( szFeatureString ), COPY_ALL_CHARACTERS );
		else					   Q_strncat(szFeatureString, "(SSE2) ", sizeof( szFeatureString ), COPY_ALL_CHARACTERS );
	}

	if( pi.m_bMMX )
	{
		if( MathLib_MMXEnabled() ) Q_strncat(szFeatureString, "MMX ", sizeof( szFeatureString ), COPY_ALL_CHARACTERS );
		else					   Q_strncat(szFeatureString, "(MMX) ", sizeof( szFeatureString ), COPY_ALL_CHARACTERS );
	}

	if( pi.m_bRDTSC )	Q_strncat(szFeatureString, "RDTSC ", sizeof( szFeatureString ), COPY_ALL_CHARACTERS );
	if( pi.m_bCMOV )	Q_strncat(szFeatureString, "CMOV ", sizeof( szFeatureString ), COPY_ALL_CHARACTERS );
	if( pi.m_bFCMOV )	Q_strncat(szFeatureString, "FCMOV ", sizeof( szFeatureString ), COPY_ALL_CHARACTERS );

	// Remove the trailing space.  There will always be one.
	szFeatureString[Q_strlen(szFeatureString)-1] = '\0';

	// Dump CPU information:
	if( pi.m_nLogicalProcessors == 1 )
	{
		ConDMsg( "1 CPU, Frequency: %.01f %s,  Features: %s\n", 
			fFrequency,
			szFrequencyDenomination,
			szFeatureString
			);
	} 
	else
	{
		char buffer[256] = "";
		if( pi.m_nPhysicalProcessors != pi.m_nLogicalProcessors )
		{
			Q_snprintf(buffer, sizeof( buffer ), " (%i physical)", (int) pi.m_nPhysicalProcessors );
		}

		ConDMsg( "%i CPUs%s, Frequency: %.01f %s,  Features: %s\n", 
			(int)pi.m_nLogicalProcessors,
			buffer,
			fFrequency,
			szFrequencyDenomination,
			szFeatureString
			);
	}

#if defined( _WIN32 )
	if ( s_bInitPME )
	{
		// Initialize the performance monitoring events code.
		InitPME();
	}
#endif
}

//-----------------------------------------------------------------------------
// Specifically used by the model loading code to mark models
// touched by the current map
//-----------------------------------------------------------------------------
int Host_GetServerCount( void )
{

#ifndef DEDICATED
	if ( GetBaseLocalClient().m_nSignonState >= SIGNONSTATE_NEW ||
		 ( GetBaseLocalClient().m_nSignonState >= SIGNONSTATE_CONNECTED && GetBaseLocalClient().m_bServerInfoProcessed ) )
	{
		// the server count cannot be relied on until the server info message is processed
		// the mulitple state checking state guarantees its validity
		return GetBaseLocalClient().m_nServerCount;
	}
	else
#endif
		if ( sv.m_State >= ss_loading )
		{
			return sv.GetSpawnCount();
		}
	
	// this is unfortunate, and happens, but the caller is too early in the protocol or a demo
	// cannot identify the correct server count
	// return the same count that demo will use
	return gHostSpawnCount;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void Host_PostInit()
{
	if ( serverGameDLL )
	{
		serverGameDLL->PostInit();
	}

#if !defined( DEDICATED )
	if ( g_ClientDLL )
	{
		g_ClientDLL->PostInit();
	}

	FileSystem_EndAddonStartup();
	toolframework->PostInit();

	if ( !sv.IsDedicated() )
	{
		// vgui needs other systems to finalize
		EngineVGui()->PostInit();
	}

#if defined( LINUX )
	const char en_US[] = "en_US.UTF-8";
	const char *CurrentLocale = setlocale( LC_ALL, NULL );
	if ( !CurrentLocale )
		CurrentLocale = "c";
	if ( Q_stricmp( CurrentLocale, en_US ) )
	{
		char MessageText[ 512 ];

		V_sprintf_safe( MessageText, "SetLocale('%s') failed. Using '%s'.\n"
									 "You may have limited glyph support.\n"
									 "Please install '%s' locale.",
						en_US, CurrentLocale, en_US );
		SDL_ShowSimpleMessageBox( 0, "Warning", MessageText, GetAssertDialogParent() );
	}
#endif // LINUX

	if ( serverGameDLL )
	{
		serverGameDLL->PostToolsInit();
	}

	if ( IsX360() && g_pFullFileSystem )
	{
		Msg( "\nXbox Launched From %s.\n", g_pFullFileSystem->IsLaunchedFromXboxHDD() ? "HDD" :  "DVD" );
#if defined( _X360 )
		if ( g_pXboxInstaller )
		{
			g_pXboxInstaller->SpewStatus();
		}
#endif
	}

	if ( IsX360() )
	{
		// fully setup, can now publish cvars to vxconsole
		Cbuf_AddText( Cbuf_GetCurrentPlayer(), "getcvars" );
	}
#endif
}


void HLTV_Init()
{
	Assert ( hltv == NULL );
	Assert ( hltvtest == NULL );
}

void HLTV_Shutdown()
{
	if ( hltv )
	{
		hltv->Shutdown();
		delete hltv;
		hltv = NULL;
	}

	if ( hltvtest )
	{
		delete hltvtest;
		hltvtest = NULL;
	}
}

void InstallConVarHook( void );

int g_nForkID = 0;
int g_nSocketToParentProcess = -1;

#ifdef _LINUX
#include <sys/socket.h>
#include <sys/types.h>
void SendStringToParentProcess( char const *pMsg )
{
	Assert( IsChildProcess() );
	Assert( g_nSocketToParentProcess != -1 );
	send( g_nSocketToParentProcess, pMsg, 1 + strlen( pMsg ), MSG_DONTWAIT );
}
#endif

// Check with steam to see if the requested file (requires full path) is a valid, signed binary
bool Host_IsValidSignature( const char *pFilename, bool bAllowUnknown )
{
#if defined( SWDS ) || defined(_X360)
	return true;
#else
	if ( Steam3Client().SteamUtils() )
	{
		SteamAPICall_t hAPICall = Steam3Client().SteamUtils()->CheckFileSignature( pFilename );
		bool bAPICallFailed = true;
		while ( !Steam3Client().SteamUtils()->IsAPICallCompleted(hAPICall, &bAPICallFailed) )
		{
			SteamAPI_RunCallbacks();
			ThreadSleep( 1 );
		}

		if( bAPICallFailed )
		{
			Warning( "CheckFileSignature API call on %s failed", pFilename );
		}
		else
		{
			CheckFileSignature_t result;
			Steam3Client().SteamUtils()->GetAPICallResult( hAPICall, &result, sizeof(result), result.k_iCallback, &bAPICallFailed );
			if( bAPICallFailed )
			{
				Warning( "CheckFileSignature API call on %s failed\n", pFilename );
			}
			else
			{
				if( result.m_eCheckFileSignature == k_ECheckFileSignatureValidSignature || result.m_eCheckFileSignature == k_ECheckFileSignatureNoSignaturesFoundForThisApp )
					return true;
				if ( bAllowUnknown && result.m_eCheckFileSignature == k_ECheckFileSignatureNoSignaturesFoundForThisFile )
					return true;
				Warning( "No valid signature found for %s\n", pFilename );
			}
		}
	}
	return false;
#endif
}


// Ask steam if it is ok to load this DLL.  Unsigned DLLs should not be loaded unless
// the client is running -insecure (testing a plugin for example)
// This keeps legitimate users with modified binaries from getting VAC banned because of them
bool Host_AllowLoadModule( const char *pFilename, const char *pPathID, bool bAllowUnknown )
{
#if defined( SWDS ) || defined( _X360 )
	return true;
#else
	if ( sv.IsDedicated() || IsPosix() )
	{
		// dedicated servers and Mac binaries don't check signatures
		return true;
	}
	else
	{
		// check signature
		bool bSignatureIsValid = false;

		if ( g_bAllowSecureServers && Steam3Client().SteamUtils() )
		{
			char szDllname[512];
			static const char g_pModuleExtension[] = DLL_EXT_STRING;

			V_strncpy( szDllname, pFilename, sizeof(szDllname) );
			V_SetExtension( szDllname, g_pModuleExtension, sizeof(szDllname) );
			if ( pPathID )
			{

				char szFullPath[ 512 ];
				const char *pFullPath = g_pFileSystem->RelativePathToFullPath( szDllname, pPathID, szFullPath, sizeof(szFullPath) );
				if ( !pFullPath )
				{
					Warning("Can't find %s on disk\n", szDllname );
					bSignatureIsValid = false;
				}
				else
				{
					bSignatureIsValid = Host_IsValidSignature( pFullPath, bAllowUnknown );
				}
			}
			else
			{
				bSignatureIsValid = Host_IsValidSignature( szDllname, bAllowUnknown );
			}
		}
		else
		{
			if ( g_bAllowSecureServers )
			{
				Warning("Steam is not active, running in -insecure mode.\n");
			}
			Host_DisallowSecureServers();
		}

		if ( bSignatureIsValid )
			return true;

		if ( !g_bAllowSecureServers )
		{
			Warning("Loading unsigned module %s\nAccess to secure servers is disabled.\n", pFilename );
			return true;
		}
	}

	return false;
#endif // SWDS
}

bool Host_IsSecureServerAllowed()
{
	return g_bAllowSecureServers;
}

void Host_DisallowSecureServers()
{
#if !defined(SWDS)
	g_bAllowSecureServers = false;
#endif
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void Host_Init( bool bDedicated )
{
	realtime = 0;

	// this code is called prefork. If we are going to fork, we want to delay some stuff, because we might not even be acting as a "real" server.
#ifdef _LINUX
	if ( CommandLine()->FindParm( "-fork" ) )
	{
		g_nForkID = FORK_ID_PARENT_PROCESS;
	}
#endif

#if defined(_WIN32)
	if ( CommandLine()->FindParm( "-pme" ) )
	{
		s_bInitPME = true;
	}
#endif


	if ( Host_IsSecureServerAllowed() )
	{
		// double check the engine's signature in case it was hooked/modified
		if ( !Host_AllowLoadModule( "engine" DLL_EXT_STRING, "EXECUTABLE_PATH", false ) )
		{
			// not supposed to load this but we will anyway
			Host_DisallowSecureServers();
		}
	}

	ThreadPoolStartParams_t startParams;
	if ( IsX360() )
	{
		// 360 overrides defaults, 2 computation threads distributed to core 1 and 2
		startParams.nThreads = 2;
		startParams.nStackSize = 256*1024;
		startParams.fDistribute = TRS_TRUE;
		startParams.bUseAffinityTable = true;
		startParams.iAffinityTable[0] = XBOX_PROCESSOR_2;
		startParams.iAffinityTable[1] = XBOX_PROCESSOR_4;
		ThreadSetAffinity( NULL, 1 );
	}
	// Dedicated servers should not explicitly set the main thread's affinity so that machines running multiple 
	// copies of the dedicated server can load-balance properly. 
	// For now on the PC we use SetThreadIdealProcessor instead of explicity affinity
	if ( !bDedicated && IsPC() )
	{
		// this will set ideal processor on each thread
		startParams.fDistribute = TRS_TRUE;
	}

	if ( g_pThreadPool )
	{
		g_pThreadPool->Start( startParams );
#ifdef _X360
		g_pAlternateThreadPool = CreateThreadPool();
		startParams.iAffinityTable[0] = XBOX_PROCESSOR_3;
		startParams.iAffinityTable[1] = XBOX_PROCESSOR_5;
		g_pAlternateThreadPool->Start( startParams, "AltPool" );
#endif
	}


	// From const.h, the loaded game .dll will give us the correct value which is transmitted to the client
	host_state.interval_per_tick = DEFAULT_TICK_INTERVAL;

	InstallBitBufErrorHandler();

	InstallConVarHook();
	TRACEINIT( Memory_Init(), Memory_Shutdown() );

	TRACEINIT( Con_Init(), Con_Shutdown() );

	TRACEINIT( Cbuf_Init(), Cbuf_Shutdown() );

	TRACEINIT( Cmd_Init(), Cmd_Shutdown() );	

	TRACEINIT( g_pCVar->Init(), g_pCVar->Shutdown() ); // So we can list cvars with "cvarlst"

#ifndef DEDICATED
	TRACEINIT( V_Init(), V_Shutdown() );
#endif

	//TRACEINIT( Host_InitVCR(), Host_ShutdownVCR() );

	TRACEINIT( COM_Init(), COM_Shutdown() );

#if !defined(DEDICATED) && !defined(LEFT4DEAD)
	TRACEINIT( saverestore->Init(), saverestore->Shutdown() );
#endif

	TRACEINIT( Filter_Init(), Filter_Shutdown() );

#ifndef DEDICATED
	TRACEINIT( Key_Init(), Key_Shutdown() );
#endif

	// Check for special -dev flag
	if ( CommandLine()->FindParm( "-dev" ) || ( CommandLine()->FindParm( "-allowdebug" ) && !CommandLine()->FindParm( "-nodev" ) ) )
	{
		sv_cheats.SetValue( 1 );
		developer.SetValue( 1 );
	}
#ifdef _DEBUG
	developer.SetValue( 1 );
#endif

	if ( CommandLine()->FindParm( "-nocrashdialog" ) )
	{
		// stop the various windows error message boxes from showing up (used by the auto-builder so it doesn't block on error) 
		Sys_NoCrashDialog();
	}

	// XLSP servers need to set the globals now
	if ( bDedicated && CommandLine()->FindParm( "-xlsp" ) )
	{
		extern void NET_SetDedicated();
		NET_SetDedicated();
	}

	// Setup the appid and version strings.
	Host_ParseConfiguration( bDedicated );

	// Seed the random number generator
	float flTimeToSeed = Plat_FloatTime();
	COMPILE_TIME_ASSERT( sizeof( flTimeToSeed ) == sizeof( int ) );
	RandomSeed( ( reinterpret_cast< int & >( flTimeToSeed ) ) & 0x7FFFFFFF );
	DevMsg( "Seeded random number generator @ %d ( %.3f )\n", ( reinterpret_cast< int & >( flTimeToSeed ) ) & 0x7FFFFFFF, flTimeToSeed );

	TRACEINIT( g_pSteamSocketMgr->Init(), g_pSteamSocketMgr->Shutdown() );

	TRACEINIT( NET_Init( bDedicated ), NET_Shutdown() );     

	TRACEINIT( g_GameEventManager.Init(), g_GameEventManager.Shutdown() );

	TRACEINIT( sv.Init( bDedicated ), sv.Shutdown() );

	if ( !CommandLine()->FindParm( "-nogamedll" ) )
	{
		SV_InitGameDLL();
	}

	// Allow master server interface to register its commands
	TRACEINIT( g_pMaster->Init(), g_pMaster->Shutdown() );

	TRACEINIT( g_Log.Init(), g_Log.Shutdown() );

	TRACEINIT( HLTV_Init(), HLTV_Shutdown() );

	ConDMsg( "Heap: %5.2f Mb\n", host_parms.memsize/(1024.0f*1024.0f) );

	// Deal with Gore Settings
	Host_CheckGore();

#if !defined( DEDICATED )
	if ( !bDedicated )
	{
		TRACEINIT( CL_Init(), CL_Shutdown() );

		// NOTE: This depends on the mod search path being set up
		TRACEINIT( InitMaterialSystem(), ShutdownMaterialSystem() );

		TRACEINIT( modelloader->Init(), modelloader->Shutdown() );

		TRACEINIT( StaticPropMgr()->Init(), StaticPropMgr()->Shutdown() );

		TRACEINIT( InitStudioRender(), ShutdownStudioRender() );

		TRACEINIT( g_pMatchFramework->Init(), g_pMatchFramework->Shutdown() );

		//startup vgui
		TRACEINIT( EngineVGui()->Init(), EngineVGui()->Shutdown() );

		TRACEINIT( TextMessageInit(), TextMessageShutdown() );

		TRACEINIT( ClientDLL_Init(), ClientDLL_Shutdown() );

		TRACEINIT( SCR_Init(), SCR_Shutdown() );

		TRACEINIT( R_Init(), R_Shutdown() ); 

		TRACEINIT( Decal_Init(), Decal_Shutdown() );

		// hookup interfaces
		EngineVGui()->Connect();
	}
	else
#endif
	{
		TRACEINIT( InitMaterialSystem(), ShutdownMaterialSystem() );

		TRACEINIT( modelloader->Init(), modelloader->Shutdown() );

		TRACEINIT( StaticPropMgr()->Init(), StaticPropMgr()->Shutdown() );

		TRACEINIT( InitStudioRender(), ShutdownStudioRender() );

		if ( g_pMatchFramework )	// Match framework is unloaded early in dedicated server scenario [no TRACE]
			g_pMatchFramework->Init();

		TRACEINIT( Decal_Init(), Decal_Shutdown() );

#ifndef DEDICATED
		GetBaseLocalClient().m_nSignonState = SIGNONSTATE_NONE; // disable client
#endif
	}

	if ( IsPC() )
	{
#if !defined(NO_STEAM)
		// on PC, enable FCVAR_DEVELOPMENTONLY cvars if we're logged into beta or dev universes.  They remain hidden & disabled otherwise.
		EUniverse eUniverse = GetSteamUniverse();
		if ( g_bRunningFromPerforce || ( eUniverse == k_EUniverseBeta ) || ( eUniverse == k_EUniverseDev ) )
		{
			cv->EnableDevCvars();
		}

		FileSystem_BeginAddonStartup();
		const double addonStart = Plat_FloatTime();
		// Update the add-on search path now that we know our app ID. We need this in order to copy over and activate addons that 
		// were installed while the game wasn't running
		ConCommand *pCommand = (ConCommand*)dynamic_cast< const ConCommand* >( g_pCVar->FindCommand( "update_addon_paths" ) );
		if ( pCommand )
		{
			char const *argv[ 1 ] = { "update_addon_paths" };

			CCommand cmd( 1, argv );
			pCommand->Dispatch( cmd );
		}
		pCommand = (ConCommand*)dynamic_cast< const ConCommand* >( g_pCVar->FindCommand( "mission_reload" ) );
		if ( pCommand )
		{
			char const *argv[ 1 ] = { "mission_reload" };

			CCommand cmd( 1, argv );
			pCommand->Dispatch( cmd );
		}
		Msg( "Addons: paths through mission_reload %.2f ms\n", ( Plat_FloatTime() - addonStart ) * 1000 );
#endif 
	}
	else if ( IsX360() )
	{
		// on 360, enable FCVAR_DEVELOPMENTONLY cvars always.  No cvars are accessible to customers on X360.
		cv->EnableDevCvars();
	}

#ifndef DEDICATED
	memset( g_bConfigCfgExecuted, 0, sizeof(g_bConfigCfgExecuted) );

	Host_ReadConfiguration( -1, false );

	COM_InitAudioPaths();

	TRACEINIT( S_Init(), S_Shutdown() );

	// Audio system initializes after matchmaking, so need to explicitly
	// set the voice interface extension
	IEngineVoice *pIEngineVoice = NULL;
#ifdef _X360
	pIEngineVoice = Audio_GetXVoice();
#elif ( defined( _WIN32 ) || defined( POSIX ) ) && !defined( NO_STEAM )
	pIEngineVoice = Audio_GetEngineVoiceSteam();
#else
	pIEngineVoice = Audio_GetEngineVoiceStub();
#endif

	if ( !pIEngineVoice )
	{
		Warning( "Using IEngineVoice extension stub!\n" );
		pIEngineVoice = Audio_GetEngineVoiceStub();
	}
	g_pMatchFramework->GetMatchExtensions()->RegisterExtensionInterface(
		IENGINEVOICE_INTERFACE_VERSION, pIEngineVoice );
#endif

	// Execute valve.rc
#ifdef _X360
	// the 360 version loads a 3d background
	Cbuf_AddText( Cbuf_GetCurrentPlayer(), "exec valve.360.rc\n" );
#else
	Cbuf_AddText( Cbuf_GetCurrentPlayer(), "exec valve.rc\n" );
#endif

	// Execute mod-specfic settings, without falling back based on search path.
	// This lets us set overrides for games while letting mods of those games
	// use the default settings.
	if ( g_pFileSystem->FileExists( "//mod/cfg/modsettings.cfg" ) )
	{
		Cbuf_AddText( Cbuf_GetCurrentPlayer(), "exec modsettings.cfg mod\n" );
	}

	// Mark DLL as active
	//	eng->SetNextState( InEditMode() ? IEngine::DLL_PAUSED : IEngine::DLL_ACTIVE );

	TelemetryTick();

	// Initialize processor subsystem, and print relevant information:
	Host_InitProcessor();

	// Mark hunklevel at end of startup
	Hunk_AllocName( 0, "-HOST_HUNKLEVEL-" );
	host_hunklevel = Hunk_LowMark();

#ifdef SOURCE_MT
	if ( CommandLine()->FindParm( "-swapcores" ) )
	{
		V_swap( g_nMaterialSystemThread, g_nServerThread );
	}
#endif

	Host_AllowQueuedMaterialSystem( false );

	// Finished initializing
	host_initialized = true;

	host_checkheap = CommandLine()->FindParm( "-heapcheck" ) ? true : false;

	if ( host_checkheap )
	{
#if defined( _WIN32 )
		if ( _heapchk() != _HEAPOK )
		{
			Sys_Error( "Host_Init:  _heapchk() != _HEAPOK\n" );
		}
#endif
	}

	// go directly to run state with no active game
	HostState_Init();

	// check for reslist generation
	if ( CommandLine()->FindParm( "-makereslists" ) )
	{
		MapReslistGenerator().StartReslistGeneration();
	}

	// check for devshot generation
	if ( CommandLine()->FindParm( "-makedevshots" ) )
	{
		DevShotGenerator().StartDevShotGeneration();
	}

	// if running outside of steam and NOT a dedicated server then phone home (or if "-phonehome" is passed on the command line)
	if ( !sv.IsDedicated() || CommandLine()->FindParm( "-phonehome" ) )
	{
		// In debug, only run this check if -phonehome is on the command line (so a debug build will "just work").
		if ( IsDebug() && CommandLine()->FindParm( "-phonehome" ) )
		{
			phonehome->Init();
			phonehome->Message( IPhoneHome::PHONE_MSG_ENGINESTART, NULL );
		}
	}

	Host_PostInit();
	EndLoadingUpdates();

	CMatRenderContextPtr pRenderContext( g_pMaterialSystem );
	pRenderContext->SetNonInteractiveTempFullscreenBuffer( NULL, MATERIAL_NON_INTERACTIVE_MODE_STARTUP );
	pRenderContext->SetNonInteractivePacifierTexture( NULL, 0, 0, 0 );

	// disable future render target allocation
	g_pMaterialSystem->FinishRenderTargetAllocation();

	if ( CommandLine()->FindParm( "-profileinit" ) )
	{
		Cbuf_AddText( Cbuf_GetCurrentPlayer(), "quit\n" );
	}
}

//-----------------------------------------------------------------------------
// Adds hints to the loader to keep resources that are in the transition volume,
// as they may not be part of the next map's reslist.
//-----------------------------------------------------------------------------
void AddTransitionResources( CSaveRestoreData *pSaveData, const char *pLevelName, const char *pLandmarkName )
{
	if ( IsPC() )
	{
		return;
	}

	// get the bit marked for the next level
	int transitionMask = 0;
	for ( int i = 0; i < pSaveData->levelInfo.connectionCount; i++ )
	{
		if ( !Q_stricmp( pLevelName, pSaveData->levelInfo.levelList[i].mapName ) && !Q_stricmp( pLandmarkName, pSaveData->levelInfo.levelList[i].landmarkName ) )
		{
			transitionMask = 1<<i;
			break;
		}
	}
	
	if ( !transitionMask )
	{
		// nothing to do
		return;
	}

	const char *pModelName;
	bool bHasHumans = false;
	for ( int i = 0; i < pSaveData->NumEntities(); i++ )
	{
		if ( pSaveData->GetEntityInfo(i)->flags & transitionMask )
		{
			// this entity will cross the transition and needs to be preserved
			// add to the next map's resource list which effectively keeps it from being purged
			// only care about the actual mdl and not any of its dependants
			pModelName = pSaveData->GetEntityInfo(i)->modelname.ToCStr();
			g_pQueuedLoader->AddMapResource( pModelName );

			// humans require a post pass
			if ( !bHasHumans && V_stristr( pModelName, "models/humans" ) )
			{
				bHasHumans = true;
			}
		}
	}

	if ( bHasHumans )
	{
		// the presence of any human entity in the transition needs to ensure all the human mdls stay
		int count = modelloader->GetCount();
		for ( int i = 0; i < count; i++ )
		{
			pModelName = modelloader->GetName( modelloader->GetModelForIndex( i ) );
			if ( V_stristr( pModelName, "models/humans" ) )
			{
				g_pQueuedLoader->AddMapResource( pModelName );
			}
		}
	}
}

void Host_Changelevel( bool loadfromsavedgame, const char *mapname, const char *start )
{
	char			level[MAX_QPATH];
	char			_startspot[MAX_QPATH];
	char			*startspot;
	char			oldlevel[MAX_QPATH];
#if !defined(DEDICATED)
	CSaveRestoreData *pSaveData = NULL;
	bool bTransitionBySave = false;
#endif

	if ( !sv.IsActive() )
	{
		ConMsg("Only the server may changelevel\n");
		return;
	}

#ifndef DEDICATED
	// FIXME:  Even needed?
	if ( demoplayer->IsPlayingBack() )
	{
		ConMsg("Changelevel invalid during demo playback\n");
		return;
	}

	if ( !sv.IsDedicated() )
	{
		EngineVGui()->SetProgressLevelName( mapname );
	}
	SCR_BeginLoadingPlaque( mapname );
#endif

	g_pFileSystem->AsyncFinishAll();

#if !defined DEDICATED
	// stop sounds (especially looping!)
	S_StopAllSounds(true);
#endif

	Q_strncpy( level, mapname, sizeof( level ) );
	if ( !start )
		startspot = NULL;
	else
	{
		Q_strncpy (_startspot, start, sizeof( _startspot ) );
		startspot = _startspot;
	}

	Warning( "---- Host_Changelevel ----\n" );
	SV_CheckForFlushMemory( sv.GetMapName(), mapname );

	if ( IsX360() )
	{
		// Reset material system temporary memory (frees up memory for map loading)
		materials->ResetTempHWMemory( true );
	}

#if !defined( DEDICATED )
	// Always save as an xsave if we're on the X360
	saverestore->SetIsXSave( IsX360() );

	// Add on time passed since the last time we kept track till this transition
	int iAdditionalSeconds = g_ServerGlobalVariables.curtime - saverestore->GetMostRecentElapsedTimeSet();
	int iElapsedSeconds = saverestore->GetMostRecentElapsedSeconds() + iAdditionalSeconds;
	int iElapsedMinutes = saverestore->GetMostRecentElapsedMinutes() + ( iElapsedSeconds / 60 );
	saverestore->SetMostRecentElapsedMinutes( iElapsedMinutes );
	saverestore->SetMostRecentElapsedSeconds( ( iElapsedSeconds % 60 ) );

	if ( bTransitionBySave )
	{
		char comment[80];
		// Pass in the total elapsed time so it gets added to the elapsed time for this map.
		serverGameDLL->GetSaveComment( 
			comment, 
			sizeof( comment ),
			saverestore->GetMostRecentElapsedMinutes(),
			saverestore->GetMostRecentElapsedSeconds() );

		if ( !saverestore->SaveGameSlot( "_transition", comment, false, true, mapname, startspot ) )
		{
			Warning( "Failed to save data for transition\n" );
			SCR_EndLoadingPlaque();
			return;
		}

		// Not going to load a save after the transition, so add this map's elapsed time to the total elapsed time
		int totalSeconds = g_ServerGlobalVariables.curtime + saverestore->GetMostRecentElapsedSeconds();
		saverestore->SetMostRecentElapsedMinutes( (int)( totalSeconds / 60.0f ) + saverestore->GetMostRecentElapsedMinutes() );
		saverestore->SetMostRecentElapsedSeconds( (int)fmod( totalSeconds, 60.0f ) );
	}
#endif

	Q_strncpy( oldlevel, sv.GetMapName(), sizeof( oldlevel ) );

#if !defined(DEDICATED)
	if ( loadfromsavedgame )
	{
		if ( !bTransitionBySave )
		{
			// save the current level's state
			saverestore->SaveGameState( true, &pSaveData );

			if ( !pSaveData )
			{
				Warning( "Failed to save data for transition\n" );
				SCR_EndLoadingPlaque();
				return;
			}
		}

		// ensure resources in the transition volume stay
		AddTransitionResources( pSaveData, level, startspot ); 
	}
#endif
	g_pServerPluginHandler->LevelShutdown();

#if !defined(DEDICATED)
	audiosourcecache->LevelShutdown();
#endif

	sv.InactivateClients();

#if !defined(DEDICATED)
	saverestore->FinishAsyncSave();
#endif

	if ( IsUsingMasterLegacyMode() && g_pMaster && g_pMaster->RestartOnLevelChange() )
	{
		Cbuf_Clear( Cbuf_GetCurrentPlayer());
		Cbuf_AddText( Cbuf_GetCurrentPlayer(), "quit\n" );
		return;
	}

	if ( sv.RestartOnLevelChange() )
	{
		Cbuf_Clear( Cbuf_GetCurrentPlayer() );
		Cbuf_AddText( Cbuf_GetCurrentPlayer(), "quit\n" );
		return;
	}

	DownloadListGenerator().OnLevelLoadStart(level);

	if ( !sv.SpawnServer( level, startspot ) )
	{
		return;
	}

#ifndef DEDICATED
	if ( loadfromsavedgame )
	{
		if ( !bTransitionBySave )
		{
			// Finish saving gamestate
			saverestore->Finish( pSaveData );
		}

		g_ServerGlobalVariables.curtime = sv.GetTime();

		audiosourcecache->LevelInit( level );
		g_pServerPluginHandler->LevelInit( level, CM_EntityString(), oldlevel, startspot, true, false );

		sv.SetPaused( true ); // pause until client connects
		sv.m_bLoadgame = true;
	}
	else
#endif
	{
		g_ServerGlobalVariables.curtime = sv.GetTime();
#if !defined(DEDICATED)
		audiosourcecache->LevelInit( level );
#endif
		g_pServerPluginHandler->LevelInit( level, CM_EntityString(), NULL, NULL, false, false );
	}

	SV_ActivateServer();

#if !defined(DEDICATED)
	// Offset stored elapsed time by the current elapsed time for this new map
	int maptime = sv.GetTime();
	int minutes = (int)( maptime / 60.0f );
	int seconds = (int)fmod( maptime, 60.0f );
	saverestore->SetMostRecentElapsedMinutes( saverestore->GetMostRecentElapsedMinutes() - minutes );
	saverestore->SetMostRecentElapsedSeconds( saverestore->GetMostRecentElapsedSeconds() - seconds );
#endif

	NotifyDedicatedServerUI("UpdateMap");

	DownloadListGenerator().OnLevelLoadEnd();
}

// There's a version of this in bsplib.cpp!!!  Make sure that they match.
void GetPlatformMapPath( const char *pMapPath, char *pPlatformMapPath, int maxLength )
{
	Q_strncpy( pPlatformMapPath, pMapPath, maxLength );

	// It's OK for this to be NULL on the dedicated server.
	if( g_pMaterialSystemHardwareConfig )
	{
		Q_StripExtension( pMapPath, pPlatformMapPath, maxLength );
		Q_strncat( pPlatformMapPath, ".bsp", maxLength, COPY_ALL_CHARACTERS );
	}
}

/*
===============================================================================

SERVER TRANSITIONS

===============================================================================
*/
bool Host_NewGame( char *mapName, bool loadGame, bool bBackgroundLevel, bool bSplitScreenConnect, const char *pszOldMap, const char *pszLandmark )
{
	if ( CommandLine()->CheckParm( "-ioidlecheck" ) )
	{
		g_pFileSystem->SetIODelayAlarm( 0.5 );
	}
	VPROF( "Host_NewGame" );
	COM_TimestampedLog( "Host_NewGame" );

	// reset some convars if loading background map
	if ( bBackgroundLevel )
		ResetGameConVarsToDefaults();

	char previousMapName[MAX_PATH];
	char dxMapName[MAX_PATH];
	GetPlatformMapPath( mapName, dxMapName, MAX_PATH );
	Q_strncpy( previousMapName, host_map.GetString(), sizeof( previousMapName ) );
	host_map.SetValue( dxMapName );

#ifndef DEDICATED
	if ( !sv.IsDedicated() )
	{
		EngineVGui()->SetProgressLevelName( mapName );
	}
	SCR_BeginLoadingPlaque( mapName );
#endif

	Warning( "---- Host_NewGame ----\n" );
	SV_CheckForFlushMemory( previousMapName, mapName );

	if ( IsX360() )
	{
		// Reset material system temporary memory (frees up memory for map loading)
		materials->ResetTempHWMemory( true );
	}

	MapReslistGenerator().OnLevelLoadStart(mapName);
	DownloadListGenerator().OnLevelLoadStart(mapName);

	if ( !loadGame )
	{
		VPROF( "Host_NewGame_HostState_RunGameInit" );
		HostState_RunGameInit();
	}

	// init network mode
	VPROF_SCOPE_BEGIN( "Host_NewGame_SpawnServer" );

	NET_SetMutiplayer( sv.IsMultiplayer() );
	if ( !sv.IsMultiplayer() )
		NET_SetMutiplayer( g_pMatchFramework->GetMatchTitle()->IsMultiplayer() );

	NET_ListenSocket( sv.m_Socket, true );	// activated server TCP socket

	// let's not have any servers with no name
	Host_EnsureHostNameSet();

	if ( !sv.SpawnServer ( mapName, NULL ) )
		return false;

	sv.m_bIsLevelMainMenuBackground = bBackgroundLevel;
	ConColorMsg( Color( 0, 255, 0 ), "Host_NewGame on map %s%s\n",
		mapName, sv.IsLevelMainMenuBackground() ? " (background map)" : "" );

	VPROF_SCOPE_END();

	// make sure the time is set
	g_ServerGlobalVariables.curtime = sv.GetTime();

	COM_TimestampedLog( "serverGameDLL->LevelInit" );

#ifndef DEDICATED
	EngineVGui()->UpdateProgressBar(PROGRESS_LEVELINIT);

	audiosourcecache->LevelInit( mapName );
#endif

	g_pServerPluginHandler->LevelInit( mapName, CM_EntityString(), pszOldMap, pszLandmark, loadGame, bBackgroundLevel );

	if ( loadGame )
	{
		sv.SetPaused( true );		// pause until all clients connect
		sv.m_bLoadgame = true;
		g_ServerGlobalVariables.curtime = sv.GetTime();
	}

	if( !SV_ActivateServer() )
	{
		return false;
	}

	// Connect the local client when a "map" command is issued.
	if ( !sv.IsDedicated() )
	{
		COM_TimestampedLog( "Stuff 'connect localhost' to console" );

		int nNumPlayers = 1;

		if( IsX360() && !bBackgroundLevel )
		{
#ifdef _X360
			// on the 360 we need to ask matchmaking how many players to connect.
			nNumPlayers = XBX_GetNumGameUsers();
#endif
		}
		
		if ( bSplitScreenConnect )
		{
			Assert( !bBackgroundLevel );
			nNumPlayers = host_state.max_splitscreen_players;
		}

		char str[512];
		if ( nNumPlayers > 1 )
		{
			Q_snprintf( str, sizeof( str ), "connect_splitscreen localhost:%d %d", sv.GetUDPPort(), nNumPlayers );
		}
		else
		{
			Q_snprintf( str, sizeof( str ), "connect localhost:%d", sv.GetUDPPort() );
		}
		Cbuf_AddText( Cbuf_GetCurrentPlayer(), str );
	}
	else
	{
		// Dedicated server triggers map load here.
		GetTestScriptMgr()->CheckPoint( "FinishedMapLoad" );
	}

#ifndef DEDICATED
	if ( !loadGame )
	{
		// clear the most recent remember save, so the level will just restart if the player dies
		saverestore->ForgetRecentSave();
	}

	saverestore->SetMostRecentElapsedMinutes( 0 );
	saverestore->SetMostRecentElapsedSeconds( 0 );
#endif

	if (MapReslistGenerator().IsEnabled())
	{
		MapReslistGenerator().OnLevelLoadEnd();
	}
	DownloadListGenerator().OnLevelLoadEnd();
	return true;
}

void Host_FreeStateAndWorld( bool server )
{
	Assert( host_initialized );
	Assert( host_hunklevel );

	// If called by the client and we are running a listen server, just ignore
	if ( !server && sv.IsActive() )
		return;

	// HACKHACK: You can't clear the hunk unless the client data is free
	// since this gets called by the server, it's necessary to wipe the client
	// in case we are on a listen server
#ifndef DEDICATED
	if ( server && !sv.IsDedicated() )
	{
		CL_ClearState();
	}
#endif

	// The world model relies on the low hunk, so we need to force it to unload
	if ( host_state.worldmodel )
	{
		modelloader->UnreferenceModel( host_state.worldmodel, IModelLoader::FMODELLOADER_SERVER );
		modelloader->UnreferenceModel( host_state.worldmodel, IModelLoader::FMODELLOADER_CLIENT );
		host_state.SetWorldModel( NULL );
	}

	modelloader->UnloadUnreferencedModels();

	g_TimeLastMemTest = 0;
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void Host_FreeToLowMark( bool server )
{
	Assert( host_initialized );
	Assert( host_hunklevel );

	// If called by the client and we are running a listen server, just ignore
	if ( !server && sv.IsActive() )
		return;

	CM_FreeMap();

	if ( host_hunklevel )
	{
		// See if we are going to obliterate any malloc'd pointers
		Hunk_FreeToLowMark(host_hunklevel);
	}
}
//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void Host_Shutdown(void)
{
	extern void ShutdownMixerControls();

	if ( host_checkheap )
	{
#ifdef _WIN32
		if ( _heapchk() != _HEAPOK )
		{
			Sys_Error( "Host_Shutdown (top):  _heapchk() != _HEAPOK\n" );
		}
#endif
	}

	// Check for recursive shutdown, should never happen
	static bool shutting_down = false;
	if ( shutting_down )
	{
		Msg( "Recursive shutdown!!!\n" );
		return;
	}
	shutting_down = true;

	phonehome->Message( IPhoneHome::PHONE_MSG_ENGINEEND, NULL );
	phonehome->Shutdown();

#ifndef DEDICATED
	// Store active configuration settings
	Host_WriteConfiguration( -1, "config.cfg" ); 
#endif

	// Disconnect from server
	Host_Disconnect(true);

#ifndef DEDICATED
	// keep ConMsg from trying to update the screen
	scr_disabled_for_loading = true;
#endif

#if defined VOICE_OVER_IP && !defined DEDICATED && !defined( NO_VOICE )
	Voice_Deinit();
#endif // VOICE_OVER_IP

	// TODO, Trace this
	CM_FreeMap();

	host_initialized = false;

#if defined(VPROF_ENABLED)
	VProfRecord_Shutdown();
#endif

#if !defined DEDICATED
	if ( !sv.IsDedicated() )
	{
		TRACESHUTDOWN( Decal_Shutdown() );

		TRACESHUTDOWN( R_Shutdown() );

		TRACESHUTDOWN( SCR_Shutdown() );

		TRACESHUTDOWN( ClientDLL_Shutdown() );

		TRACESHUTDOWN( TextMessageShutdown() );

		TRACESHUTDOWN( EngineVGui()->Shutdown() );

		if ( g_pMatchFramework )
		{
			TRACESHUTDOWN( g_pMatchFramework->Shutdown() );
		}

		TRACESHUTDOWN( S_Shutdown() );

		TRACESHUTDOWN( StaticPropMgr()->Shutdown() );

		// Model loader must shutdown before StudioRender
		// because it calls into StudioRender
		TRACESHUTDOWN( modelloader->Shutdown() );

		TRACESHUTDOWN( ShutdownStudioRender() );

		TRACESHUTDOWN( ShutdownMaterialSystem() );

		TRACESHUTDOWN( CL_Shutdown() );
	}
	else
#endif
	{
		if ( g_pMatchFramework )	// Match framework is unloaded early in dedicated server scenario [no TRACE]
			g_pMatchFramework->Shutdown();

#ifndef DEDICATED
		TRACESHUTDOWN( S_Shutdown() );
#endif

		TRACESHUTDOWN( Decal_Shutdown() );

		TRACESHUTDOWN( modelloader->Shutdown() );

		TRACESHUTDOWN( ShutdownStudioRender() );

		TRACESHUTDOWN( StaticPropMgr()->Shutdown() );

		TRACESHUTDOWN( ShutdownMaterialSystem() );
	}

	TRACESHUTDOWN( HLTV_Shutdown() );

	TRACESHUTDOWN( g_Log.Shutdown() );

#if !defined( DEDICATED )
	TRACESHUTDOWN( Steam3Client().Shutdown() );
#endif

	TRACESHUTDOWN( g_pMaster->Shutdown() );

	TRACESHUTDOWN( sv.Shutdown() );

	TRACESHUTDOWN( g_GameEventManager.Shutdown() );

	TRACESHUTDOWN( NET_Shutdown() );

	TRACESHUTDOWN( g_pSteamSocketMgr->Shutdown() );

#ifndef DEDICATED
	TRACESHUTDOWN( Key_Shutdown() );
#ifndef _X360
	TRACESHUTDOWN( ShutdownMixerControls() );
#endif
#endif

	TRACESHUTDOWN( Filter_Shutdown() );

#if !defined(DEDICATED) && !defined(LEFT4DEAD)
	TRACESHUTDOWN( saverestore->Shutdown() );
#endif

	TRACESHUTDOWN( COM_Shutdown() );

	// TRACESHUTDOWN( Host_ShutdownVCR() );
#ifndef DEDICATED
	TRACESHUTDOWN( V_Shutdown() );
#endif

	TRACESHUTDOWN( g_pCVar->Shutdown() );

	TRACESHUTDOWN( Cmd_Shutdown() );

	TRACESHUTDOWN( Cbuf_Shutdown() );

	TRACESHUTDOWN( Con_Shutdown() );

	TRACESHUTDOWN( Memory_Shutdown() );

	if ( g_pThreadPool )
		g_pThreadPool->Stop();

	DTI_Term();
	ServerDTI_Term();

#if defined(_WIN32)
	if ( s_bInitPME )
	{
		ShutdownPME();
	}
#endif

	if ( host_checkheap )
	{
#ifdef _WIN32
		if ( _heapchk() != _HEAPOK )
		{
			Sys_Error( "Host_Shutdown (bottom):  _heapchk() != _HEAPOK\n" );
		}
#endif
	}
}

//-----------------------------------------------------------------------------
// Centralize access to enabling QMS.
//-----------------------------------------------------------------------------
bool Host_AllowQueuedMaterialSystem( bool bAllow )
{
#if !defined DEDICATED
	g_bAllowThreadedSound = bAllow;
	// NOTE: Moved this to materialsystem for integrating with other mqm changes
	return g_pMaterialSystem->AllowThreading( bAllow, g_nMaterialSystemThread );
#else
	return false;
#endif
}

void Host_EnsureHostNameSet()
{
	// if there is host name set, set one
	if ( host_name.GetString()[0] == 0 )
	{
		const char *szHostName = "";
#ifndef DEDICATED
		// if this is a PC listen server and there is a logged-on Steam user, use the user's Steam name as the host name
		if ( IsPC() && !sv.IsDedicated() && Steam3Client().SteamUser() )
		{
			if ( Steam3Client().SteamUser()->BLoggedOn() )
			{
				szHostName = Steam3Client().SteamFriends()->GetPersonaName();
			}
		}
#endif
		// if all else fails, use the game description as the host name
		if ( !szHostName[0] )
		{
			szHostName = serverGameDLL->GetGameDescription();
		}
		host_name.SetValue( szHostName );
	}
}

//-----------------------------------------------------------------------------
// XBOX DEMO SUPPORT
//-----------------------------------------------------------------------------
#if  defined( _X360 ) && defined( _DEMO )

static float	g_Host_flActiveDemoTimeout;		// the current timeout
static float	g_Host_flDefaultDemoTimeout;	// the demo harness mandatory timeout, can be 0
static float	g_Host_flDemoTimeoutRemainder;	// tracks the suspend time
static bool		g_Host_bLaunchedFromShell;		// our execution is governed by an executive harness
static bool		g_Host_bDemoUserActivity;		// any key activity ever, changes context per demo run rules
static bool		g_Host_bDemoExiting;
static bool		g_Host_bDemoTimeoutEnabled;

//-----------------------------------------------------------------------------
// Sets up the Xbox demo timeouts. An Xbox demo may be launched with a mandatory
// timeout. 0=never timeout.
//-----------------------------------------------------------------------------
void Host_SetupDemoTimeout()
{
	g_Host_flActiveDemoTimeout = 0;
	g_Host_flDefaultDemoTimeout = 0;
	g_Host_flDemoTimeoutRemainder = 0;

	int launchSize;
	unsigned int launchID;
	void *pLaunchData;
	bool bValid = XboxLaunch()->GetLaunchData( &launchID, &pLaunchData, &launchSize );

	if ( bValid && launchID != VALVE_LAUNCH_ID )
	{
		// launched from some wierd demo harness
		g_Host_bLaunchedFromShell = true;
		g_Host_bDemoUserActivity = true;
	}

	if ( bValid && launchID == LAUNCH_DATA_DEMO_ID )
	{
		if ( ((LD_DEMO*)pLaunchData)->dwRunmode == XLDEMO_RUNMODE_USERSELECTED )
		{
			// need to track the "user selected" demo mode state
			// dictates timeout becavior rules, same as kiosk mode, where user preses any key
			g_Host_bDemoUserActivity = true;
		}

		// decode the supplied millisecond timeout
		// 0 = never timeout
		DWORD timeout = ((LD_DEMO*)pLaunchData)->dwTimeout;
		if ( timeout )
		{
			timeout /= 1000;
			if ( timeout <= 3 )
			{
				// cannot support a near instant timeout
				// this works, causes less issues, MS does not test to the exact second
				timeout = 3;
			}
			g_Host_flDefaultDemoTimeout = timeout;
			g_Host_flActiveDemoTimeout = Plat_FloatTime() + g_Host_flDefaultDemoTimeout;
		}
	}

	// explicitly disabled until enable allows
	g_Host_bDemoTimeoutEnabled = false;

	Msg( "Demo Default Timeout: %.2f seconds, Interactive: %s\n", g_Host_flDefaultDemoTimeout, g_Host_bDemoUserActivity ? "Yes" : "No" );
}

//-----------------------------------------------------------------------------
// Restarts the demo timer, optional key activity changes the demo into "user selected"
// mode.
//-----------------------------------------------------------------------------
void Host_RestartDemoTimeout( bool bKeyActivity )
{
	// called by key activity or by code where the demo timer is allowed to restart
	if ( g_Host_flDefaultDemoTimeout )
	{
		// reset to the harness supplied default
		g_Host_flActiveDemoTimeout = Plat_FloatTime() + g_Host_flDefaultDemoTimeout;
		g_Host_flDemoTimeoutRemainder = 0;
	}

	// track any key activity
	g_Host_bDemoUserActivity |= bKeyActivity;
}

//-----------------------------------------------------------------------------
// Enable/Disable the demo timer. Critical contexts, loading/FMV are allowed
// to suspend the demo timer.
//-----------------------------------------------------------------------------
void Host_EnableDemoTimeout( bool bEnable )
{
	g_Host_bDemoTimeoutEnabled = bEnable;

	// per docs, any user activity flips us into interactive mode, where the timeout is paused during loading/FMV
	// in non-interactive mode, the timeouts run, and fire when expiry and allowed (i.e. after the loading/FMV)
	if ( g_Host_bDemoUserActivity )
	{
		if ( !bEnable )
		{
			// temporarily disable the demo timeout
			// code will re-establish when critical (i.e. loading) operation completes
			if ( g_Host_flActiveDemoTimeout )
			{
				// per docs, must restore the timeout after the suspension has cleared
				// save the amount of timeout remaining
				g_Host_flDemoTimeoutRemainder = g_Host_flActiveDemoTimeout - Plat_FloatTime();

				// temp disable timeouts
				g_Host_flActiveDemoTimeout = 0;
			}
		}
		else if ( g_Host_flDefaultDemoTimeout )
		{
			// only restore the timeout if the shell configured one
			if ( g_Host_flDemoTimeoutRemainder )
			{
				// the timeout continues from where it was paused
				g_Host_flActiveDemoTimeout = Plat_FloatTime() + g_Host_flDemoTimeoutRemainder;
				g_Host_flDemoTimeoutRemainder = 0;
			}
			else
			{
				// There is no remainder, likely due to key activity during a disabled context (FMV or loading).
				// This condition (changing from kiosk to userselected during a FMV/loading) is undoc'd so better
				// for the customer if the timeout restarts.
				g_Host_flActiveDemoTimeout = Plat_FloatTime() + g_Host_flDefaultDemoTimeout;
			}
		}
	}
}

//-----------------------------------------------------------------------------
// Called frequently to poll the demo timer.
//-----------------------------------------------------------------------------
void Host_CheckDemoTimeout( bool bForce )
{
	if ( bForce || 
		( g_Host_bDemoTimeoutEnabled && g_Host_flActiveDemoTimeout && 
		( Plat_FloatTime() >= g_Host_flActiveDemoTimeout ) ) )
	{
		Msg( "Demo Timeout!\n" );

		g_Host_bDemoExiting = true;
		g_Host_bDemoUserActivity |= bForce;

		// one time only trigger
		// shutdown any possibility of duplicate demo timeout
		g_Host_bDemoTimeoutEnabled = false;
		g_Host_flActiveDemoTimeout = 0;
		g_Host_flDefaultDemoTimeout = 0;
	
		EngineVGui()->OnDemoTimeout();
	}
}

//-----------------------------------------------------------------------------
// Called frequently to poll the demo timer.
//-----------------------------------------------------------------------------
bool Host_IsDemoHostedFromShell()
{
	return g_Host_bLaunchedFromShell;
}

bool Host_IsDemoExiting()
{
	return g_Host_bDemoExiting;
}

CON_COMMAND_F( demo_exit, "", FCVAR_HIDDEN )
{
	Host_CheckDemoTimeout( true );
}

#endif
