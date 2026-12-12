#include <gtest/gtest.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "tier1/interface.h"
#include "vscript/ivscript.h"

class VScript : public testing::Test
{
protected:
    HMODULE module = nullptr;
    IScriptManager *manager = nullptr;
    IScriptVM *vm = nullptr;

    void SetUp() override
    {
        module = LoadLibraryW(L"vscript.dll");
        ASSERT_NE(module, nullptr) << GetLastError();
        auto factory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(module, "CreateInterface"));
        ASSERT_NE(factory, nullptr);
        manager = static_cast<IScriptManager *>(factory(VSCRIPT_INTERFACE_VERSION, nullptr));
        ASSERT_NE(manager, nullptr);
        vm = manager->CreateVM(SL_SQUIRREL);
        ASSERT_NE(vm, nullptr);
        EXPECT_EQ(vm->GetLanguage(), SL_SQUIRREL);
    }

    void TearDown() override
    {
        if (vm) manager->DestroyVM(vm);
        if (module) FreeLibrary(module);
    }
};

TEST_F(VScript, PreservesIntegerBitsAbove32)
{
    ASSERT_EQ(vm->Run("local wide = 1 << 40; wide_result <- wide / (1 << 24);"), SCRIPT_DONE);
    ScriptVariant_t value;
    ASSERT_TRUE(vm->GetValue("wide_result", &value));
    EXPECT_EQ(value.GetType(), FIELD_INTEGER);
    EXPECT_EQ(static_cast<int>(value), 65536);
    vm->ReleaseValue(value);
}

TEST_F(VScript, PreservesNativeUInt64WhenPushingToSquirrel)
{
    const ScriptVariant_t input(uint64(1) << 40);
    ASSERT_EQ(input.GetType(), FIELD_UINT64);
    ASSERT_TRUE(vm->SetValue("wide_input", input));
    ASSERT_EQ(vm->Run("high_bits <- wide_input >> 32;"), SCRIPT_DONE);
    ScriptVariant_t value;
    ASSERT_TRUE(vm->GetValue("high_bits", &value));
    EXPECT_EQ(value.GetType(), FIELD_INTEGER);
    EXPECT_EQ(static_cast<int>(value), 256);
    vm->ReleaseValue(value);
}

TEST_F(VScript, NativeVectorBindingIsAvailableToMods)
{
    ASSERT_EQ(vm->Run("distance_result <- Vector(2, 3, 6).Length();"), SCRIPT_DONE);
    ScriptVariant_t value;
    ASSERT_TRUE(vm->GetValue("distance_result", &value));
    EXPECT_EQ(value.GetType(), FIELD_FLOAT);
    EXPECT_FLOAT_EQ(static_cast<float>(value), 7.0f);
    vm->ReleaseValue(value);
}
