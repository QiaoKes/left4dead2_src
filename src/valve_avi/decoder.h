#pragma once
#include <cstdint>
#include <memory>

namespace Video
{
// Custom I/O keeps the Source filesystem's mount order and path handling.
struct Reader
{
    virtual int Read(uint8_t *dst, int bytes) = 0;
    virtual int64_t Seek(int64_t offset, int origin) = 0;
    virtual int64_t Size() const = 0;
};

class Decoder
{
    struct State;
    std::unique_ptr<State> state;
public:
    Decoder();
    ~Decoder();
    bool Open(Reader &file, bool audio, bool useDevice = true);
    bool Rewind();
    bool Next(uint8_t *bgra, bool playAudio);
    int width = 0, height = 0, frames = 0, tracks = 0;
    double fps = 0;
    uint64_t decodedSamples = 0, audioSamples = 0;
};
}
