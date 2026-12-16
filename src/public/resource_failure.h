#pragma once

#include "filesystem.h"
#include "tier0/threadtools.h"
#include "tier1/strtools.h"

namespace ResourceFailure
{
// Keep only recent fingerprints. A changed mount or failure must be reportable.
class Recent
{
public:
	bool First( const char *message )
	{
		uint64 hash = 14695981039346656037ULL;
		for ( const unsigned char *p = (const unsigned char *)message; *p; ++p )
			hash = ( hash ^ *p ) * 1099511628211ULL;
		AUTO_LOCK( m_Mutex );
		for ( uint64 previous : m_Entries )
			if ( previous == hash )
				return false;
		m_Entries[m_Next++ % ARRAYSIZE( m_Entries )] = hash;
		return true;
	}
private:
	CThreadFastMutex m_Mutex;
	uint64 m_Entries[512] = {};
	unsigned m_Next = 0;
};

// OpenEx identifies the winning VPK. RelativePathToFullPath can instead
// synthesize a MOD path. Probe only failures whose loaders kept no open path.
inline bool Describe( IFileSystem *fs, const char *file, const char *pathID,
	const char *resolved, const char *reason, const char *fallback, char *out, int size )
{
	char *probe = NULL;
	bool found = resolved && *resolved;
	if ( !found && fs )
	{
		FileHandle_t handle = fs->OpenEx( file, "rb", 0, pathID, &probe );
		if ( handle != FILESYSTEM_INVALID_HANDLE )
		{
			found = true;
			fs->Close( handle );
			resolved = probe;
		}
	}
	V_snprintf( out, size, "RESOURCE_FAILURE file=\"%s\" source=\"%s\" reason=\"%s\" fallback=\"%s\"\n",
		file, !found ? "<missing>" : resolved && *resolved ? resolved : "<unresolved>", reason, fallback );
	free( probe );
	return found;
}

inline void Report( IFileSystem *fs, const char *file, const char *pathID,
	const char *reason, const char *fallback, const char *resolved = NULL, bool optional = false )
{
	char message[2048];
	if ( !Describe( fs, file, pathID, resolved, reason, fallback, message, sizeof( message ) ) && optional )
		return;
	static Recent recent;
	if ( recent.First( message ) )
		Warning( "%s", message );
}
}
