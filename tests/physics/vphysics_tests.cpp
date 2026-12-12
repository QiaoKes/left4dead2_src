#include <gtest/gtest.h>
#include <memory>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "gametrace.h"
#include "vphysics_interface.h"
#include "vcollide_parse.h"
#include "vphysics/collision_set.h"

class VPhysics : public testing::Test
{
protected:
    HMODULE module = nullptr;
    IPhysics *physics = nullptr;
    IPhysicsCollision *collision = nullptr;
    IPhysicsSurfaceProps *surfaces = nullptr;
    IPhysicsEnvironment *world = nullptr;
    bool initialized = false;

    void SetUp() override
    {
        module = LoadLibraryW(L"vphysics.dll");
        ASSERT_NE(module, nullptr) << GetLastError();
        auto factory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(module, "CreateInterface"));
        ASSERT_NE(factory, nullptr);
        physics = static_cast<IPhysics *>(factory(VPHYSICS_INTERFACE_VERSION, nullptr));
        collision = static_cast<IPhysicsCollision *>(factory(VPHYSICS_COLLISION_INTERFACE_VERSION, nullptr));
        surfaces = static_cast<IPhysicsSurfaceProps *>(factory(VPHYSICS_SURFACEPROPS_INTERFACE_VERSION, nullptr));
        ASSERT_NE(physics, nullptr);
        ASSERT_NE(collision, nullptr);
        ASSERT_NE(surfaces, nullptr);
        initialized = physics->Init() == INIT_OK;
        ASSERT_TRUE(initialized);
    }

    void TearDown() override
    {
        if (world) physics->DestroyEnvironment(world);
        if (initialized)
        {
            physics->DestroyAllCollisionSets();
            physics->Shutdown();
        }
        if (module) FreeLibrary(module);
    }
};

TEST_F(VPhysics, BoxTracesPreserveSourceCoordinates)
{
    auto *shape = collision->BBoxToCollide(Vector(-8, -8, -8), Vector(8, 8, 8));
    ASSERT_NE(shape, nullptr);
    Ray_t ray;
    trace_t hit;
    ray.Init(Vector(-32, 0, 0), Vector(32, 0, 0));
    collision->TraceBox(ray, shape, Vector(0, 0, 0), QAngle(0, 0, 0), &hit);
    // Source stops the trace 1/32 inch before the surface.
    EXPECT_NEAR(hit.fraction, (24.0f - 1.0f / 32.0f) / 64.0f, 1e-5f);
    EXPECT_NEAR(hit.plane.normal.x, -1.0f, 1e-5f);
    ray.Init(Vector(-32, 12, 0), Vector(32, 12, 0));
    collision->TraceBox(ray, shape, Vector(0, 0, 0), QAngle(0, 0, 0), &hit);
    EXPECT_FLOAT_EQ(hit.fraction, 1.0f);
}

TEST_F(VPhysics, SerializedCapsuleRetainsItsRadius)
{
    const auto destroy = [this](CPhysCollide *shape) { collision->DestroyCollide(shape); };
    using Shape = std::unique_ptr<CPhysCollide, decltype(destroy)>;
    Shape capsule(collision->CreateCapsule(Vector(0, 0, -8), Vector(0, 0, 8), 3), destroy);
    ASSERT_NE(capsule, nullptr);
    const int size = collision->CollideSize(capsule.get());
    // The on-disk collision data is independent of the host pointer width.
    ASSERT_EQ(size, 200);
    std::vector<char> bytes(size);
    ASSERT_EQ(collision->CollideWrite(bytes.data(), capsule.get()), size);
    Shape restored(collision->UnserializeCollide(bytes.data(), size, 0), destroy);
    ASSERT_NE(restored, nullptr);
    EXPECT_FLOAT_EQ(collision->GetExtraRadius(restored.get()), 3.0f);
}

TEST_F(VPhysics, ModSurfacePropertiesResolveCaseInsensitively)
{
    surfaces->ParseSurfaceData("test_surfaces.txt",
        "test_rubber { friction 0.75 elasticity 0.6 walkleft test.Footstep }");
    const int index = surfaces->GetSurfaceIndex("Test_Rubber");
    ASSERT_GE(index, 0);
    const auto *surface = surfaces->GetSurfaceData(index);
    ASSERT_NE(surface, nullptr);
    EXPECT_FLOAT_EQ(surface->physics.friction, 0.75f);
    EXPECT_FLOAT_EQ(surface->physics.elasticity, 0.6f);
    EXPECT_STREQ(surfaces->GetString(surface->sounds.walkStepLeft), "test.footstep");
}

TEST_F(VPhysics, RagdollDataRestoresCollisionPairsAndFriction)
{
    auto *pairs = physics->FindOrCreateCollisionSet(1, 4);
    ASSERT_NE(pairs, nullptr);
    auto *parser = collision->VPhysicsKeyParserCreate(
        "collisionrules { collisionpair \"0,2\" } "
        "animatedfriction { AnimFrictionMin 0.25 AnimFrictionMax 2 AnimFrictionTimeHold 3 }");
    ASSERT_NE(parser, nullptr);
    ragdollcollisionrules_t rules;
    rules.Defaults(physics, pairs);
    parser->ParseCollisionRules(&rules, nullptr);
    EXPECT_TRUE(pairs->ShouldCollide(0, 2));
    EXPECT_TRUE(pairs->ShouldCollide(2, 0));
    EXPECT_FALSE(pairs->ShouldCollide(0, 1));
    EXPECT_STREQ(parser->GetCurrentBlockName(), "animatedfriction");
    ragdollanimatedfriction_t friction{};
    parser->ParseRagdollAnimatedFriction(&friction, nullptr);
    EXPECT_FLOAT_EQ(friction.minFriction, 0.25f);
    EXPECT_FLOAT_EQ(friction.maxFriction, 2.0f);
    EXPECT_FLOAT_EQ(friction.timeHold, 3.0f);
    EXPECT_TRUE(parser->Finished());
    collision->VPhysicsKeyParserDestroy(parser);
}

TEST_F(VPhysics, ForcedSleepStopsAnAwakeBody)
{
    world = physics->CreateEnvironment();
    ASSERT_NE(world, nullptr);
    world->SetSimulationTimestep(0.02f);
    // Advance past the initial wake-up boundary before measuring one full gravity tick.
    world->ResetSimulationClock();
    world->Simulate(0.01f);
    ASSERT_NEAR(world->GetSimulationTime(), 0.01f, 1e-6f);
    world->SetAlternateGravity(Vector(0, 0, -220));
    objectparams_t params{};
    params.mass = 1;
    params.inertia = 1;
    params.volume = 33.510322f;
    params.enableCollisions = true;
    params.pName = "TestSleep";
    auto *ball = world->CreateSphereObject(2, 0, Vector(0, 0, 32), QAngle(0, 0, 0), &params, false);
    ASSERT_NE(ball, nullptr);
    ball->SetUseAlternateGravity(true);
    ball->Wake();
    world->Simulate(0.023f);
    Vector velocity;
    ball->GetVelocity(&velocity, nullptr);
    EXPECT_NEAR(velocity.z, -4.4f, 1e-4f);
    EXPECT_FALSE(ball->IsAsleep());
    world->ForceObjectsToSleep(&ball, 1);
    EXPECT_TRUE(ball->IsAsleep());
    world->DestroyObject(ball);
}

TEST_F(VPhysics, SphereFallsAndSettlesOnFloor)
{
    world = physics->CreateEnvironment();
    ASSERT_NE(world, nullptr);
    world->SetGravity(Vector(0, 0, -500));
    world->SetSimulationTimestep(0.02f);
    auto *shape = collision->BBoxToCollide(Vector(-128, -128, -8), Vector(128, 128, 0));
    ASSERT_NE(shape, nullptr);
    const QAngle angles(0, 0, 0);
    objectparams_t params{};
    params.mass = 1;
    params.inertia = 1;
    params.enableCollisions = true;
    params.pName = "TestFloor";
    auto *floor = world->CreatePolyObjectStatic(shape, 0, Vector(0, 0, 0), angles, &params);
    ASSERT_NE(floor, nullptr);
    params.volume = 33.510322f;
    params.pName = "TestSphere";
    auto *ball = world->CreateSphereObject(2, 0, Vector(0, 0, 32), angles, &params, false);
    ASSERT_NE(ball, nullptr);
    ball->Wake();
    for (int step = 0; step < 100; ++step)
        world->Simulate(0.02f);
    Vector position, velocity;
    ball->GetPosition(&position, nullptr);
    ball->GetVelocity(&velocity, nullptr);
    EXPECT_NEAR(position.z, 2.38906f, 0.001f);
    EXPECT_NEAR(velocity.z, 0.0f, 0.001f);
    world->DestroyObject(ball);
    world->DestroyObject(floor);
}
