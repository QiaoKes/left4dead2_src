#include <gtest/gtest.h>
#include "stdshaders/optional_texture.h"

namespace
{
struct Texture
{
	bool failed;
	bool IsError() const { return failed; }
};

struct Parameter
{
	const char *name;
	Texture *texture;
	int resolutions = 0;

	bool IsTexture() const { return texture != nullptr; }
	const char *GetStringValue() const { return name; }
	Texture *GetTextureValue()
	{
		++resolutions;
		return texture;
	}
};

TEST( OptionalTexture, SkipsAbsentAndUnloadedParameters )
{
	Parameter unloaded{ "detail/metal", nullptr };
	EXPECT_FALSE( IsFailedOptionalTexture<Parameter>( nullptr ) );
	EXPECT_FALSE( IsFailedOptionalTexture( &unloaded ) );
	EXPECT_EQ( unloaded.resolutions, 0 );
}

TEST( OptionalTexture, DoesNotResolveLocalCubemapAtMaterialLoad )
{
	Texture placeholder{ true };
	Parameter local{ "env_cubemap", &placeholder };
	EXPECT_FALSE( IsFailedOptionalTexture( &local ) );
	EXPECT_EQ( local.resolutions, 0 );

	Parameter file{ "env_cubemap_custom", &placeholder };
	EXPECT_TRUE( IsFailedOptionalTexture( &file ) );
}

TEST( OptionalTexture, UsesCurrentLoadResultAndKeepsValidNeighbors )
{
	Texture missing{ true }, valid{ false };
	Parameter reflection{ "environment maps/nuke2", &missing };
	Parameter normal{ "metal/normal", &valid };
	EXPECT_TRUE( IsFailedOptionalTexture( &reflection ) );
	EXPECT_FALSE( IsFailedOptionalTexture( &normal ) );
	reflection.texture = &valid;
	EXPECT_FALSE( IsFailedOptionalTexture( &reflection ) );
}
}
