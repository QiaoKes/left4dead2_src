#include "decoder.h"
#include <algorithm>
#include <array>
#include <vector>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}

namespace Video
{
namespace
{
int ReadPacket(void *opaque, uint8_t *dst, int bytes)
{
    int read = static_cast<Reader *>(opaque)->Read(dst, bytes);
    return read > 0 ? read : AVERROR_EOF;
}

int64_t SeekPacket(void *opaque, int64_t offset, int origin)
{
    auto &reader = *static_cast<Reader *>(opaque);
    return origin == AVSEEK_SIZE ? reader.Size() : reader.Seek(offset, origin & ~AVSEEK_FORCE);
}

struct AudioOutput
{
    HWAVEOUT device = nullptr;
    struct Buffer
    {
        WAVEHDR header{};
        std::vector<int16_t> samples;
    };
    std::array<Buffer, 32> queue;
    void Open(DWORD rate)
    {
        WAVEFORMATEX format{WAVE_FORMAT_PCM, 2, rate, rate * 4, 4, 16, 0};
        if (waveOutOpen(&device, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
            device = nullptr;
    }
    void Reset()
    {
        if (!device) return;
        waveOutReset(device);
        for (auto &b : queue)
            if (b.header.dwFlags & WHDR_PREPARED)
                waveOutUnprepareHeader(device, &b.header, sizeof(b.header));
    }
    ~AudioOutput()
    {
        Reset();
        if (device) waveOutClose(device);
    }
    size_t Write(const std::vector<float> &mix)
    {
        if (!device || mix.empty()) return 0;
        for (auto &b : queue)
        {
            auto &h = b.header;
            if (h.dwFlags & WHDR_INQUEUE) continue;
            if ((h.dwFlags & WHDR_PREPARED) && waveOutUnprepareHeader(device, &h, sizeof(h))) continue;
            b.samples.resize(mix.size());
            std::transform(mix.begin(), mix.end(), b.samples.begin(), [](float sample) {
                return static_cast<int16_t>(std::clamp(sample, -1.0f, 1.0f) * 32767);
            });
            h = {};
            h.lpData = reinterpret_cast<char *>(b.samples.data());
            h.dwBufferLength = DWORD(b.samples.size() * sizeof(int16_t));
            if (waveOutPrepareHeader(device, &h, sizeof(h)) || waveOutWrite(device, &h, sizeof(h))) return 0;
            return mix.size() / 2;
        }
        return 0;
    }
};
}

struct Decoder::State
{
    AVIOContext *io = nullptr;
    AVFormatContext *format = nullptr;
    AVPacket *packet = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();
    SwsContext *convert = nullptr;
    // Video plus front stereo, center, LFE and surround stereo in L4D2 intro.bik.
    std::array<AVCodecContext *, 5> codecs{};
    AudioOutput output;
    std::vector<float> mix;

    ~State()
    {
        for (auto &ctx : codecs) avcodec_free_context(&ctx);
        sws_freeContext(convert);
        av_frame_free(&frame);
        av_packet_free(&packet);
        avformat_close_input(&format);
        if (io) av_freep(&io->buffer);
        avio_context_free(&io);
    }
    bool OpenStream(unsigned stream)
    {
        auto *params = format->streams[stream]->codecpar;
        auto *codec = avcodec_find_decoder(params->codec_id);
        if (!codec) return false;
        auto &ctx = codecs[stream];
        ctx = avcodec_alloc_context3(codec);
        return ctx && avcodec_parameters_to_context(ctx, params) >= 0 && avcodec_open2(ctx, codec, nullptr) >= 0;
    }

    void Mix(int index)
    {
        auto *ctx = codecs[index];
        if (!ctx || avcodec_send_packet(ctx, packet) < 0) return;
        size_t offset = 0;
        while (avcodec_receive_frame(ctx, frame) == 0)
        {
            const bool planar = frame->format == AV_SAMPLE_FMT_FLTP;
            if (!planar && frame->format != AV_SAMPLE_FMT_FLT) return;
            const int channels = frame->ch_layout.nb_channels;
            if (channels < 1 || channels > 2 || offset + frame->nb_samples > 192000) return;
            if (mix.size() < 2 * (offset + frame->nb_samples)) mix.resize(2 * (offset + frame->nb_samples));
            const float gain = index == 1 ? 1.0f : index == 3 ? 0.25f : 0.7071f;
            for (int ch = 0; ch < 2; ++ch)
            {
                int source = ch % channels;
                auto *data = reinterpret_cast<float *>(frame->data[planar ? source : 0]);
                for (int i = 0; i < frame->nb_samples; ++i)
                    mix[2 * (offset + i) + ch] += gain * data[planar ? i : channels * i + source];
            }
            offset += frame->nb_samples;
        }
    }
};

Decoder::Decoder() : state(std::make_unique<State>()) {}
Decoder::~Decoder() = default;

bool Decoder::Open(Reader &file, bool audio, bool useDevice)
{
    auto &s = *state;
    auto *bink = av_find_input_format("bink");
    s.format = avformat_alloc_context();
    if (!s.format || !s.frame || !s.packet || !bink) return false;
    constexpr int bufferSize = 65536;
    auto *buffer = static_cast<uint8_t *>(av_malloc(bufferSize));
    if (!buffer) return false;
    s.io = avio_alloc_context(buffer, bufferSize, 0, &file, ReadPacket, nullptr, SeekPacket);
    if (!s.io) { av_free(buffer); return false; }
    s.format->pb = s.io;
    s.format->flags |= AVFMT_FLAG_CUSTOM_IO;
    if (avformat_open_input(&s.format, nullptr, bink, nullptr) < 0 || !s.format->nb_streams) return false;
    auto *stream = s.format->streams[0];
    width = stream->codecpar->width;
    height = stream->codecpar->height;
    fps = av_q2d(av_inv_q(stream->time_base));
    if (stream->codecpar->codec_id != AV_CODEC_ID_BINKVIDEO ||
        width < 1 || width > 4096 || height < 1 || height > 4096 ||
        stream->duration <= 0 || stream->duration > INT_MAX || !(fps > 0 && fps <= 240) || !s.OpenStream(0))
        return false;
    frames = int(stream->duration);
    if (audio && s.format->nb_streams > 1)
    {
        int rate = s.format->streams[1]->codecpar->sample_rate;
        for (unsigned i = 1; i < s.format->nb_streams && i < s.codecs.size(); ++i)
        {
            auto *params = s.format->streams[i]->codecpar;
            if (params->sample_rate != rate || !s.OpenStream(i)) break;
            ++tracks;
        }
        if (tracks && useDevice) s.output.Open(rate);
    }
    return true;
}

bool Decoder::Rewind()
{
    auto &s = *state;
    s.output.Reset();
    if (av_seek_frame(s.format, 0, 0, AVSEEK_FLAG_BACKWARD) < 0) return false;
    for (auto *ctx : s.codecs) if (ctx) avcodec_flush_buffers(ctx);
    return true;
}

bool Decoder::Next(uint8_t *bgra, bool playAudio)
{
    auto &s = *state;
    s.mix.clear();
    // The Bink demuxer returns all tracks belonging to a frame before the video packet.
    for (;;)
    {
        av_packet_unref(s.packet);
        if (av_read_frame(s.format, s.packet) < 0) return false;
        const unsigned index = s.packet->stream_index;
        if (index == 0) break;
        if (playAudio && index <= unsigned(tracks)) s.Mix(index);
    }
    if (avcodec_send_packet(s.codecs[0], s.packet) < 0 || avcodec_receive_frame(s.codecs[0], s.frame) < 0)
        return false;
    if (s.frame->width != width || s.frame->height != height) return false;
    s.convert = sws_getCachedContext(s.convert, width, height, AVPixelFormat(s.frame->format),
        width, height, AV_PIX_FMT_BGRA, SWS_BILINEAR, nullptr, nullptr, nullptr);
    int stride[] = {width * 4, 0, 0, 0};
    uint8_t *dst[] = {bgra, nullptr, nullptr, nullptr};
    if (!s.convert || sws_scale(s.convert, s.frame->data, s.frame->linesize, 0, height, dst, stride) != height)
        return false;
    decodedSamples += s.mix.size() / 2;
    audioSamples += s.output.Write(s.mix);
    return true;
}
}
