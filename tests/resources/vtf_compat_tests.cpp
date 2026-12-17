#include <gtest/gtest.h>
#include <memory>
#include <vector>
#include "tier1/utlbuffer.h"
#include "vtf/vtf.h"

namespace
{
using Texture = std::unique_ptr<IVTFTexture, decltype(&DestroyVTFTexture)>;

// Match the VTF 7.5 layout of tgxl_day's metal_generic_002.vtf, including
// its zero start frame and inline CRC. The bytes identify each subresource.
void MakeCube(CUtlBuffer& data, int minor, int frames)
{
    VTFFileHeader_t h{};
    memcpy(h.fileTypeString, "VTF", 4);
    h.version[0] = 7;
    h.version[1] = minor;
    h.headerSize = sizeof(h) + 2 * sizeof(ResourceEntryInfo);
    h.width = h.height = 64;
    h.depth = 1;
    h.numFrames = frames;
    h.numMipLevels = 7;
    h.flags = TEXTUREFLAGS_ENVMAP;
    h.imageFormat = IMAGE_FORMAT_RGBA16161616F;
    h.lowResImageFormat = IMAGE_FORMAT_UNKNOWN;
    h.numResources = 2;
    data.Put(&h, sizeof(h));
    data.PutUnsignedInt(VTF_LEGACY_RSRC_IMAGE);
    data.PutUnsignedInt(h.headerSize);
    data.PutUnsignedInt(MK_VTF_RSRC_ID('C','R','C') | RSRCF_HAS_NO_DATA_CHUNK);
    data.PutUnsignedInt(0);
    for (int mip = 6; mip >= 0; --mip)
        for (int frame = 0; frame < frames; ++frame)
            for (int face = 0; face < (minor == 5 ? 6 : 7); ++face)
            {
                const int edge = 64 >> mip;
                std::vector<unsigned char> bytes(edge * edge * 8, 1 + mip + frame * 64 + face * 8);
                data.Put(bytes.data(), static_cast<int>(bytes.size()));
            }
}

TEST(VtfCompatibility, SixFaceHdrAndLegacySpheremapUseIndependentMipOffsets)
{
    Texture texture(CreateVTFTexture(), DestroyVTFTexture);
    EXPECT_EQ(VTFFileHeaderSize(7, 5), VTFFileHeaderSize(7, 4));
    EXPECT_EQ(VTFFileHeaderSize(7, 6), 0);
    for (int minor : {5, 4, 5})
    {
        CUtlBuffer data;
        MakeCube(data, minor, 2);
        const int count = minor == 5 ? 6 : 7;
        ASSERT_TRUE(texture->Unserialize(data, true));
        ASSERT_EQ(texture->FaceCount(), count);
        ASSERT_EQ(texture->FileSize(), data.TellPut());
        const int skipped = texture->FileSize(1);
        EXPECT_EQ(skipped, data.TellPut() - 64 * 64 * 8 * count * 2);
        data.SeekGet(CUtlBuffer::SEEK_HEAD, 0);
        ASSERT_TRUE(texture->Unserialize(data));
        for (int mip = 0; mip < 7; ++mip)
            for (int frame = 0; frame < 2; ++frame)
                for (int face = 0; face < count; ++face)
                {
                    int offset, size;
                    texture->ImageFileInfo(frame, face, mip, &offset, &size);
                    ASSERT_GE(offset, 96);
                    ASSERT_LE(offset + size, data.TellPut());
                    auto* pixels = texture->ImageData(frame, face, mip);
                    EXPECT_EQ(*pixels, 1 + mip + frame * 64 + face * 8);
                    EXPECT_EQ(memcmp(pixels, static_cast<unsigned char*>(data.Base()) + offset, size), 0);
                }
        CUtlBuffer output;
        ASSERT_TRUE(texture->Serialize(output));
        EXPECT_EQ(static_cast<VTFFileHeader_t*>(output.Base())->version[1], minor);
        CUtlBuffer reduced(data.Base(), skipped, CUtlBuffer::READ_ONLY);
        ASSERT_TRUE(texture->Unserialize(reduced, false, 1));
        EXPECT_EQ(texture->Width(), 32);
        EXPECT_EQ(*texture->ImageData(1, 5, 0), 1 + 1 + 64 + 40);
    }
}

TEST(VtfCompatibility, ValidateHdrFileSizeDictionaryAndVersion)
{
    Texture texture(CreateVTFTexture(), DestroyVTFTexture);
    CUtlBuffer data;
    MakeCube(data, 5, 1);
    ASSERT_EQ(data.TellPut(), 262224);
    CUtlBuffer truncated(data.Base(), data.TellPut() - 1, CUtlBuffer::READ_ONLY);
    EXPECT_FALSE(texture->Unserialize(truncated));
    auto* h = static_cast<VTFFileHeader_t*>(data.Base());
    auto* image = reinterpret_cast<ResourceEntryInfo*>(h + 1);
    auto valid = [&]() {
        CUtlBuffer header(data.Base(), 96, CUtlBuffer::READ_ONLY);
        return texture->Unserialize(header, true);
    };
    EXPECT_TRUE(valid());
    image->resData = 95;
    EXPECT_FALSE(valid());
    image->resData = 96;
    image->eType |= RSRCF_HAS_NO_DATA_CHUNK;
    EXPECT_FALSE(valid());
    image->eType = VTF_LEGACY_RSRC_IMAGE;
    h->numMipLevels = 8;
    EXPECT_FALSE(valid());
    h->numMipLevels = 7;
    h->version[1] = 6;
    EXPECT_FALSE(valid());
}

TEST(VtfCompatibility, OrdinaryCompressedTextureKeepsOneFace)
{
    Texture texture(CreateVTFTexture(), DestroyVTFTexture);
    ASSERT_TRUE(texture->Init(64, 512, 1, IMAGE_FORMAT_DXT1, 0, 1));
    for (int mip = 0; mip < texture->MipCount(); ++mip)
        memset(texture->ImageData(0, 0, mip), mip, texture->ComputeMipSize(mip));
    CUtlBuffer data;
    ASSERT_TRUE(texture->Serialize(data));
    auto* h = static_cast<VTFFileHeader_t*>(data.Base());
    EXPECT_EQ(h->version[1], 4);
    h->version[1] = 5;
    ASSERT_TRUE(texture->Unserialize(data));
    EXPECT_EQ(texture->FaceCount(), 1);
    EXPECT_EQ(texture->FileSize(), data.TellPut());
    EXPECT_EQ(*texture->ImageData(0, 0, 9), 9);
}
}
