#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include "ivoicecodec.h"
#include <windows.h>

namespace {

class Speex : public testing::TestWithParam<int>
{
protected:
    void SetUp() override
    {
        module = LoadLibraryW(L"vaudio_speex.dll");
        ASSERT_NE(module, nullptr) << GetLastError();
        const auto factory = reinterpret_cast<CreateInterfaceFn>(
            GetProcAddress(module, CREATEINTERFACE_PROCNAME));
        ASSERT_NE(factory, nullptr);
        encoder.reset(static_cast<IVoiceCodec*>(factory("vaudio_speex", nullptr)));
        decoder.reset(static_cast<IVoiceCodec*>(factory("vaudio_speex", nullptr)));
        ASSERT_NE(encoder, nullptr);
        ASSERT_NE(decoder, nullptr);
        ASSERT_TRUE(encoder->Init(GetParam()));
        ASSERT_TRUE(decoder->Init(GetParam()));
    }

    void TearDown() override
    {
        encoder.reset();
        decoder.reset();
        if (module)
            FreeLibrary(module);
    }

    struct Release
    {
        void operator()(IVoiceCodec* codec) const { codec->Release(); }
    };

    HMODULE module = nullptr;
    std::unique_ptr<IVoiceCodec, Release> encoder;
    std::unique_ptr<IVoiceCodec, Release> decoder;
};

TEST_P(Speex, EncodesAndDecodesLegacyVoiceFrames)
{
    constexpr int frameBytes[] = {6, 15, 20, 28, 38};
    constexpr int samplesPerFrame = 160;
    constexpr int frames = 4;
    std::array<short, frames * samplesPerFrame> pcm{};
    for (size_t i = 0; i < pcm.size(); ++i)
        pcm[i] = static_cast<short>(10000.0 * std::sin(i * 0.22));

    std::array<char, frames * 38> compressed{};
    const auto* samples = reinterpret_cast<const char*>(pcm.data());
    EXPECT_EQ(encoder->Compress(samples, 80, compressed.data(), sizeof(compressed), false), 0);
    const int length = encoder->Compress(samples + 80 * sizeof(short), int(pcm.size()) - 80,
                                         compressed.data(), sizeof(compressed), true);
    ASSERT_EQ(length, frameBytes[GetParam() - 1] * frames);

    std::array<short, frames * samplesPerFrame> decoded{};
    EXPECT_EQ(decoder->Decompress(compressed.data(), length, reinterpret_cast<char*>(decoded.data()),
                                  sizeof(decoded)), decoded.size());
    EXPECT_TRUE(std::any_of(decoded.begin(), decoded.end(), [](short s) { return std::abs(s) > 100; }));
    // A reset between talk spurts must discard any incomplete previous frame.
    EXPECT_EQ(encoder->Compress(samples, 80, compressed.data(), sizeof(compressed), false), 0);
    EXPECT_TRUE(encoder->ResetState());
    EXPECT_TRUE(decoder->ResetState());
    EXPECT_EQ(encoder->Compress(samples, 80, compressed.data(), sizeof(compressed), false), 0);
    EXPECT_EQ(encoder->Compress(samples, 1, compressed.data(), sizeof(compressed), true),
              frameBytes[GetParam() - 1]);
}

INSTANTIATE_TEST_SUITE_P(VoiceQuality, Speex, testing::Range(1, 6));

} // namespace
