#pragma once

#include "tier0/threadtools.h"

// Bound idle memory, not concurrent simulations. Nested systems may request
// another buffer before the caller can return its own.
template <int ParticleCount>
class CParticleKillBufferPool
{
public:
	~CParticleKillBufferPool()
	{
		while ( m_nIdle )
			delete[] m_Idle[--m_nIdle];
	}

	int32 *Acquire()
	{
		{
			AUTO_LOCK( m_Mutex );
			if ( m_nIdle )
				return m_Idle[--m_nIdle];
		}
		return new int32[ParticleCount];
	}

	void Release( int32 *pBuffer )
	{
		if ( !pBuffer )
			return;
		{
			AUTO_LOCK( m_Mutex );
			if ( m_nIdle < 16 )
			{
				m_Idle[m_nIdle++] = pBuffer;
				return;
			}
		}
		delete[] pBuffer;
	}

private:
	CThreadFastMutex m_Mutex;
	int32 *m_Idle[16];
	int m_nIdle = 0;
};
