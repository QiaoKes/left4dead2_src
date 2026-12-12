#include <limits.h>
#include <string.h>

#define MINIMP3_IMPLEMENTATION
#if defined( _M_ARM64 )
// This revision's ARM clipping path uses GNU assembly, even without SIMD.
#define MINIMP3_NO_SIMD
#pragma push_macro("__ARM_ARCH")
#undef __ARM_ARCH
#endif
#include "thirdparty/minimp3.h"
#if defined( _M_ARM64 )
#pragma pop_macro("__ARM_ARCH")
#endif

#include "tier1/interface.h"
#include "vaudio/ivaudio.h"
#include "tier0/memdbgon.h"

namespace
{

class CMiniMP3Stream : public IAudioStream
{
public:
	explicit CMiniMP3Stream( IAudioStreamEvent &event ) : m_event( event )
	{
		mp3dec_init( &m_decoder );
	}

	bool Init() { return DecodeFrame(); }
	int Decode( void *pBuffer, unsigned int bufferSize ) override;
	int GetOutputBits() override { return 16; }
	int GetOutputRate() override { return m_rate; }
	int GetOutputChannels() override { return m_channels; }
	unsigned int GetPosition() override { return m_streamOffset - ( m_inputSize - m_inputPosition ); }
	void SetPosition( unsigned int position ) override;

private:
	bool DecodeFrame();

	IAudioStreamEvent &m_event;
	mp3dec_t m_decoder{};
	uint8_t m_input[16 * 1024];
	mp3d_sample_t m_pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
	int m_streamOffset = 0;
	int m_inputSize = 0;
	int m_inputPosition = 0;
	int m_pcmSize = 0;
	int m_pcmPosition = 0;
	int m_rate = 0;
	int m_channels = 0;
	bool m_eof = false;
};

bool CMiniMP3Stream::DecodeFrame()
{
	// Leave enough input for frame synchronization and reuse the bytes already read.
	while ( m_inputPosition < m_inputSize || !m_eof )
	{
		const int remaining = m_inputSize - m_inputPosition;
		if ( !m_eof && remaining < int( sizeof( m_input ) ) / 2 )
		{
			memmove( m_input, m_input + m_inputPosition, remaining );
			m_inputPosition = 0;
			const int capacity = int( sizeof( m_input ) ) - remaining;
			const int available = INT_MAX - m_streamOffset;
			const int requested = available < capacity ? available : capacity;
			const int received = m_event.StreamRequestData( m_input + remaining, requested, m_streamOffset );
			if ( received < 0 || received > requested )
				return false;
			m_streamOffset += received;
			m_inputSize = remaining + received;
			m_eof = received < capacity;
		}

		mp3dec_frame_info_t frame{};
		const int samples = mp3dec_decode_frame( &m_decoder, m_input + m_inputPosition,
			m_inputSize - m_inputPosition, m_pcm, &frame );
		if ( frame.frame_bytes == 0 )
			return false;
		m_inputPosition += frame.frame_bytes;
		if ( samples == 0 )
			continue;
		if ( m_rate && ( frame.hz != m_rate || frame.channels != m_channels ) )
			return false;
		m_rate = frame.hz;
		m_channels = frame.channels;
		m_pcmSize = samples * frame.channels * sizeof( m_pcm[0] );
		m_pcmPosition = 0;
		return true;
	}
	return false;
}

int CMiniMP3Stream::Decode( void *pBuffer, unsigned int bufferSize )
{
	const unsigned int frameBytes = m_channels * sizeof( m_pcm[0] );
	bufferSize -= bufferSize % frameBytes;
	unsigned int written = 0;
	while ( written < bufferSize )
	{
		if ( m_pcmPosition == m_pcmSize && !DecodeFrame() )
			break;
		const unsigned int available = m_pcmSize - m_pcmPosition;
		const unsigned int requested = bufferSize - written;
		const unsigned int copied = available < requested ? available : requested;
		memcpy( static_cast<unsigned char *>( pBuffer ) + written,
			reinterpret_cast<const unsigned char *>( m_pcm ) + m_pcmPosition, copied );
		m_pcmPosition += copied;
		written += copied;
	}
	return written;
}

void CMiniMP3Stream::SetPosition( unsigned int position )
{
	if ( position > INT_MAX )
		return;
	mp3dec_init( &m_decoder );
	m_eof = false;
	m_pcmPosition = m_pcmSize = 0;
	// The source can read forward only. Keep the input available after an in-buffer seek.
	const int inputStart = m_streamOffset - m_inputSize;
	if ( int( position ) >= inputStart && int( position ) < m_streamOffset )
	{
		m_inputPosition = int( position ) - inputStart;
		return;
	}
	m_streamOffset = int( position );
	m_inputPosition = m_inputSize = 0;
}

class CVAudioMiniMP3 : public IVAudio
{
public:
	IAudioStream *CreateMP3StreamDecoder( IAudioStreamEvent *pEvent ) override
	{
		if ( !pEvent )
			return nullptr;
		CMiniMP3Stream *stream = new CMiniMP3Stream( *pEvent );
		if ( stream->Init() )
			return stream;
		delete stream;
		return nullptr;
	}

	void DestroyMP3StreamDecoder( IAudioStream *pDecoder ) override { delete pDecoder; }
	void *CreateMilesAudioEngine() override { return nullptr; }
	void DestroyMilesAudioEngine( void * ) override {}
};

void *CreateVAudioMiniMP3()
{
	return new CVAudioMiniMP3;
}

}

EXPOSE_INTERFACE_FN( CreateVAudioMiniMP3, IVAudio, VAUDIO_INTERFACE_VERSION );
