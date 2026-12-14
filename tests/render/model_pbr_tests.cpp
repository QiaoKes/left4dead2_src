#include <gtest/gtest.h>
#include "../../src/materialsystem/shaderapidx11/dx11_model.h"

namespace
{
TEST( ModelPbr, EyeProjectionCannotInheritBodyPbrOrPhongProbe )
{
    for ( unsigned mode : { 1u, 2u } )
    {
        DX11::ModelDraw draw{};
        draw.skinned = true;
        draw.eye.mode = mode;
        draw.surface.phong[3] = draw.surface.options[1] = 1;
        EXPECT_FALSE( draw.AllowsPbr( false, false ) );
        EXPECT_FALSE( draw.AllowsPhongProbe( false, false ) );
        EXPECT_EQ( draw.eye.maps, 0u );
    }
}

TEST( ModelPbr, AcceptsBothSkinningPalettesAndProjectorLight )
{
    DX11::ModelDraw draw{};
    draw.skinned = true;
    EXPECT_TRUE( draw.AllowsPbr( false, false ) );
    float palette[DX11::ModelBoneLimit][12]{};
    draw.instanceBones = palette;
    draw.projector.data.colorEnabled[3] = 1;
    EXPECT_TRUE( draw.AllowsPbr( false, false ) );
    EXPECT_FALSE( draw.AllowsPbr( false, true ) );
    draw.instances = 2;
    EXPECT_FALSE( draw.AllowsPbr( false, false ) );
    draw.skinned = false;
    EXPECT_TRUE( draw.AllowsPbr( false, false ) );
}

TEST( ModelPbr, PreservesWoundsBurnAndInfectedColorEvenWithMissingMaps )
{
    DX11::ModelDraw draw{};
    draw.skinned = true;
    EXPECT_FALSE( draw.AllowsPbr( true, false ) );
    for ( auto *channel : { &draw.surface.options[2], &draw.surface.options[3], &draw.bloodColor[3] } )
    {
        *channel = 0.01f;
        EXPECT_FALSE( draw.AllowsPbr( false, false ) );
        *channel = 0;
    }
    for ( auto *map : { &draw.wound, &draw.burn, &draw.gradient } )
    {
        *map = reinterpret_cast<const DX11::Texture *>( &draw );
        EXPECT_FALSE( draw.AllowsPbr( false, false ) );
        *map = nullptr;
    }
    EXPECT_TRUE( draw.AllowsPbr( false, false ) );
}

TEST( ModelPbr, NativeProbeNeedsMaskedPhongAndRejectsSpecialPasses )
{
    DX11::ModelDraw draw{};
    draw.skinned = true;
    draw.surface.phong[3] = 2;
    EXPECT_FALSE( draw.AllowsPhongProbe( false, false ) );
    draw.surface.options[1] = 1;
    EXPECT_TRUE( draw.AllowsPhongProbe( false, false ) );
    EXPECT_FALSE( draw.AllowsPhongProbe( true, false ) );
    EXPECT_FALSE( draw.AllowsPhongProbe( false, true ) );
    draw.surface.options[1] = 0;
    draw.normal = reinterpret_cast<const DX11::Texture *>( &draw );
    EXPECT_TRUE( draw.AllowsPhongProbe( false, false ) );
    draw.gradient = draw.normal;
    EXPECT_FALSE( draw.AllowsPhongProbe( false, false ) );
    draw.gradient = nullptr;
    draw.pbr.base = draw.normal;
    EXPECT_FALSE( draw.AllowsPhongProbe( false, false ) );
    draw.pbr.base = nullptr;
    draw.projector.data.colorEnabled[3] = 1;
    EXPECT_FALSE( draw.AllowsPhongProbe( false, false ) );
    draw.projector.data.colorEnabled[3] = 0;
    draw.surface.phong[3] = 0;
    EXPECT_FALSE( draw.AllowsPhongProbe( false, false ) );
}

TEST( ModelPbr, LeavesGlowAndCoverageOnLegacyPath )
{
    DX11::ModelDraw draw{};
    for ( bool skinned : { false, true } )
    {
        draw.skinned = skinned;
        for ( auto *flag : { &draw.glow, &draw.translucent, &draw.alphaTest } )
        {
            *flag = true;
            EXPECT_FALSE( draw.AllowsPbr( false, false ) );
            *flag = false;
        }
    }
}
}
