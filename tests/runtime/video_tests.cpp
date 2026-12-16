#include <gtest/gtest.h>
#include "decoder.h"
#include <filesystem>
#include <fstream>
#include <vector>

namespace
{
class FileReader final : public Video::Reader
{
    std::ifstream stream;
    int64_t length;
public:
    explicit FileReader(const std::filesystem::path &path)
        : stream(path, std::ios::binary | std::ios::ate), length(stream.tellg()) { stream.seekg(0); }
    int Read(uint8_t *dst, int bytes) override
    {
        stream.read(reinterpret_cast<char *>(dst), bytes);
        return int(stream.gcount());
    }
    int64_t Seek(int64_t offset, int origin) override
    {
        stream.clear();
        stream.seekg(offset, origin == SEEK_SET ? std::ios::beg : origin == SEEK_CUR ? std::ios::cur : std::ios::end);
        return stream.tellg();
    }
    int64_t Size() const override { return length; }
};

TEST(VideoDecoder, RejectsTruncatedInput)
{
    class Broken final : public Video::Reader
    {
        int Read(uint8_t *, int) override { return 0; }
        int64_t Seek(int64_t, int) override { return -1; }
        int64_t Size() const override { return 0; }
    } input;
    Video::Decoder movie;
    EXPECT_FALSE(movie.Open(input, false));
}

TEST(VideoDecoder, BackgroundsAdvanceAndLoop)
{
    auto *dir = _wgetenv(L"L4D2_TEST_MEDIA");
    if (!dir) GTEST_SKIP() << "Set L4D2_TEST_MEDIA to the isolated media directory";
    for (int i = 1; i <= 5; ++i)
    {
        SCOPED_TRACE(i);
        FileReader input(std::filesystem::path(dir) / ("l4d2_background0" + std::to_string(i) + ".bik"));
        Video::Decoder movie;
        ASSERT_TRUE(movie.Open(input, false));
        EXPECT_EQ(movie.width, 1280);
        EXPECT_EQ(movie.height, 720);
        EXPECT_EQ(movie.frames, 360);
        EXPECT_DOUBLE_EQ(movie.fps, 24);
        std::vector<uint8_t> pixels(movie.width * movie.height * 4 + 64);
        ASSERT_TRUE(movie.Next(pixels.data(), false));
        const auto first = pixels;
        for (int f = 1; f < movie.frames; ++f) ASSERT_TRUE(movie.Next(pixels.data(), false)) << f;
        EXPECT_NE(first, pixels);
        EXPECT_FALSE(movie.Next(pixels.data(), false));
        ASSERT_TRUE(movie.Rewind());
        ASSERT_TRUE(movie.Next(pixels.data(), false));
        EXPECT_EQ(first, pixels);
    }
}

TEST(VideoDecoder, StartupMoviesHaveAudioTracks)
{
    auto *dir = _wgetenv(L"L4D2_TEST_MEDIA");
    if (!dir) GTEST_SKIP() << "Set L4D2_TEST_MEDIA to the isolated media directory";
    for (auto [path, count] : {std::pair{"valve.bik", 1}, std::pair{"l4d2_intro.bik", 4}})
    {
        SCOPED_TRACE(path);
        FileReader input(std::filesystem::path(dir) / path);
        Video::Decoder movie;
        ASSERT_TRUE(movie.Open(input, true, false));
        EXPECT_EQ(movie.tracks, count);
        std::vector<uint8_t> pixels(movie.width * movie.height * 4 + 64);
        ASSERT_TRUE(movie.Next(pixels.data(), true));
        const auto first = pixels;
        for (int f = 1; f < 48; ++f) ASSERT_TRUE(movie.Next(pixels.data(), true));
        EXPECT_NE(first, pixels);
        EXPECT_GE(movie.decodedSamples, 80000u);
        EXPECT_EQ(movie.audioSamples, 0u); // The test never sends sound to a physical device.
    }
}
}
