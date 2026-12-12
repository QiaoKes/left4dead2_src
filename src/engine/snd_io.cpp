//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose: 
//
// $NoKeywords: $
//
//===========================================================================//
#include "tier2/riff.h"
#include "snd_io.h"
#include "filesystem.h"
#include "filesystem_engine.h"
#include "tier1/strtools.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//-----------------------------------------------------------------------------
// Purpose: Implements Audio IO on the engine's COMMON filesystem
//-----------------------------------------------------------------------------
class COM_IOReadBinary : public IFileReadBinary
{
public:
	RiffFileHandle_t open( const char *pFileName );
	int read( void *pOutput, int size, RiffFileHandle_t file );
	void seek( RiffFileHandle_t file, int pos );
	unsigned int tell( RiffFileHandle_t file );
	unsigned int size( RiffFileHandle_t file );
	void close( RiffFileHandle_t file );
};

// Global prefix set to load IO, used when building sound caches to set a specific directory
const char *g_pSndIOPathPrefix = NULL;

// prepend sound/ to the filename -- all sounds are loaded from the sound/ directory
RiffFileHandle_t COM_IOReadBinary::open( const char *pFileName )
{
	char namebuffer[MAX_PATH];
	FileHandle_t hFile;

	if ( !V_IsAbsolutePath( pFileName) )
	{
		if ( g_pSndIOPathPrefix )
		{
			Q_snprintf( namebuffer, sizeof( namebuffer ), "%s/sound", g_pSndIOPathPrefix );
		}
		else
		{
			Q_strncpy( namebuffer, "sound", sizeof( namebuffer ) );
		}
	
		// the server is sending back sound names with slashes in front... 
		if ( pFileName[0] != '/' && pFileName[0] != '\\' )
		{
			Q_strncat( namebuffer, "/", sizeof( namebuffer ), COPY_ALL_CHARACTERS );
		}
		Q_strncat( namebuffer, pFileName, sizeof( namebuffer ), COPY_ALL_CHARACTERS );
	}
	else
	{
		Q_strncpy( namebuffer, pFileName, sizeof( namebuffer ) );
	}

	hFile = g_pFileSystem->Open( namebuffer, "rb", AUDIO_PATHID );

	return reinterpret_cast<RiffFileHandle_t>( hFile );
}

int COM_IOReadBinary::read( void *pOutput, int size, RiffFileHandle_t file )
{
	if ( !file )
		return 0;

	return g_pFileSystem->Read( pOutput, size, reinterpret_cast<FileHandle_t>( file ) );
}

void COM_IOReadBinary::seek( RiffFileHandle_t file, int pos )
{
	if ( !file )
		return;

	g_pFileSystem->Seek( reinterpret_cast<FileHandle_t>( file ), pos, FILESYSTEM_SEEK_HEAD );
}

unsigned int COM_IOReadBinary::tell( RiffFileHandle_t file )
{
	if ( !file )
		return 0;

	return g_pFileSystem->Tell( reinterpret_cast<FileHandle_t>( file ) );
}

unsigned int COM_IOReadBinary::size( RiffFileHandle_t file )
{
	if (!file)
		return 0;

	return g_pFileSystem->Size( reinterpret_cast<FileHandle_t>( file ) );
}

void COM_IOReadBinary::close( RiffFileHandle_t file )
{
	if (!file)
		return;

	g_pFileSystem->Close( reinterpret_cast<FileHandle_t>( file ) );
}

static COM_IOReadBinary io;
IFileReadBinary *g_pSndIO = &io;

