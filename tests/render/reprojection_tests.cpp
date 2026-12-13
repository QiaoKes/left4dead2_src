#include <gtest/gtest.h>
#include <limits>
#include "../../src/materialsystem/shaderapidx11/dx11_reprojection.h"

namespace
{
DX11::TemporalView MakeView(unsigned frame)
{
    DX11::TemporalView v;
    v.width = 1280;
    v.height = 720;
    v.frame = frame;
    v.view.Identity();
    VMatrix source;
    MatrixBuildPerspectiveX(source, 90, 16.0 / 9, 1, 4096);
    MatrixTranspose(source, v.projection);
    return v;
}

Vector4D ApplyClipTransform(const DX11::TemporalReprojection &params, const Vector4D &ndc)
{
    VMatrix transform;
    std::memcpy(transform.Base(), params.clipToPrevious, sizeof(params.clipToPrevious));
    Vector4D result;
    Vector4DMultiplyTranspose(transform, ndc, result);
    return result;
}
}

TEST(TemporalReprojection, StationaryCameraPreservesOffCenterSamples)
{
    auto previous = MakeView(41);
    previous.view[3][0] = 12288;
    previous.view[3][1] = -8192;
    previous.minZ = .1f;
    previous.maxZ = .9f;
    auto current = previous;
    ++current.frame;
    DX11::TemporalReprojection params;
    ASSERT_TRUE(DX11::BuildTemporalReprojection(current, previous, params));
    EXPECT_FLOAT_EQ(params.guard[0], .5f / current.width);
    EXPECT_FLOAT_EQ(params.guard[1], .5f / current.height);
    EXPECT_FLOAT_EQ(params.depth[0], .1f);
    EXPECT_FLOAT_EQ(params.depth[1], .9f);
    const Vector4D input(.25f, -.65f, .95f, 1);
    const auto result = ApplyClipTransform(params, input);
    for (int i = 0; i < 4; ++i) EXPECT_NEAR(result[i], input[i], 1e-5f);
}

TEST(TemporalReprojection, TranslationUsesPreviousEyeDepthAndTopLeftUv)
{
    auto previous = MakeView(41);
    previous.view[3][0] = 2;
    previous.view[3][1] = 1;
    previous.view[3][2] = -4;
    DX11::TemporalReprojection params;
    ASSERT_TRUE(DX11::BuildTemporalReprojection(MakeView(42), previous, params));
    const float z = params.depth[2] - params.depth[3] / 16.f;
    const auto result = ApplyClipTransform(params, Vector4D(0, 0, z, 1));
    EXPECT_NEAR(result.w * params.depth[3] / (params.depth[2] - z), 20.f, 1e-4f);
    EXPECT_NEAR(.5f + .5f * result.x / result.w, .55f, 1e-5f);
    EXPECT_NEAR(.5f - .5f * result.y / result.w, .5f - 16.f / (9 * 40), 1e-5f);
}

TEST(TemporalReprojection, SmallTurnReprojectsAndLargeTurnResets)
{
    const auto previous = MakeView(41);
    auto current = MakeView(42);
    DX11::TemporalReprojection params;
    current.view[0][0] = current.view[2][2] = .8660254f;
    current.view[0][2] = .5f;
    current.view[2][0] = -.5f;
    ASSERT_TRUE(DX11::BuildTemporalReprojection(current, previous, params));
    const auto result = ApplyClipTransform(params, Vector4D(0, 0, .9f, 1));
    EXPECT_NEAR(result.x / result.w, -.57735027f, 1e-5f);
    current.view[0][0] = current.view[2][2] = 0;
    current.view[0][2] = 1;
    current.view[2][0] = -1;
    EXPECT_FALSE(DX11::BuildTemporalReprojection(current, previous, params));
    for (float value : params.clipToPrevious) EXPECT_EQ(value, 0.f);
    EXPECT_EQ(params.depth[3], 0.f);
}

TEST(TemporalReprojection, HistoryResetKeepsCurrentViewportDepthRange)
{
    auto current = MakeView(42);
    current.minZ = .125f;
    current.maxZ = .875f;
    DX11::TemporalReprojection params;
    EXPECT_FALSE(DX11::BuildTemporalReprojection(current, {}, params));
    EXPECT_FLOAT_EQ(params.depth[0], current.minZ);
    EXPECT_FLOAT_EQ(params.depth[1], current.maxZ);

    auto previous = current;
    --previous.frame;
    ASSERT_TRUE(DX11::BuildTemporalReprojection(current, previous, params));
    current.maxZ = .625f;
    EXPECT_FALSE(DX11::BuildTemporalReprojection(current, previous, params));
    EXPECT_FLOAT_EQ(params.depth[0], current.minZ);
    EXPECT_FLOAT_EQ(params.depth[1], current.maxZ);
    for (float value : params.clipToPrevious) EXPECT_EQ(value, 0.f);
    for (float value : params.guard) EXPECT_EQ(value, 0.f);

    current.minZ = current.maxZ;
    EXPECT_FALSE(DX11::BuildTemporalReprojection(current, previous, params));
    for (float value : params.depth) EXPECT_EQ(value, 0.f);
}

TEST(TemporalReprojection, RejectsStaleInvalidOrIncompatibleViews)
{
    const auto previous = MakeView(41);
    const auto current = MakeView(42);
    DX11::TemporalReprojection params;
    EXPECT_FALSE(DX11::BuildTemporalReprojection(current, {}, params));
    EXPECT_FALSE(DX11::BuildTemporalReprojection(MakeView(43), previous, params));
    auto check = [&](auto modify) {
        auto changed = current;
        modify(changed);
        EXPECT_FALSE(DX11::BuildTemporalReprojection(changed, previous, params));
    };
    check([](auto &v) { ++v.epoch; });
    check([](auto &v) { v.width /= 2; });
    check([](auto &v) { v.height /= 2; });
    check([](auto &v) { v.minZ = .1f; });
    check([](auto &v) { v.projection[0][0] *= 2; });
    check([](auto &v) { v.view[3][0] = 128; });
    check([](auto &v) { v.view[0][0] = std::numeric_limits<float>::quiet_NaN(); });
}
