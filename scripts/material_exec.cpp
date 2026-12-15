#include <iostream>
#include <stdexcept>

struct IShaderShadow {};
struct IShaderDynamicAPI {};
struct IMaterialVar {
    int value;
    bool IsTexture() const { return value != 0; }
    int GetIntValue() const { return value; }
};
struct Hardware {
    bool SupportsPixelShaders_2_b() const { return true; }
} hardware;
static Hardware *g_pHardwareConfig = &hardware;
static int MATERIAL_VAR_VERTEXFOG;
#define IS_FLAG_SET(x) ((x) != 0)
#define Assert(x) do { if (!(x)) throw std::out_of_range(#x); } while (false)
#define IsPC() true
#define IsX360() false

// Use the generator's own definition checks, including implicit hardware combos.
#define _DEBUG 1
#include "indices.inc"
#undef _DEBUG

#define DECLARE_STATIC_VERTEX_SHADER(name) name##_Static_Index vs(nullptr, nullptr)
#define DECLARE_STATIC_PIXEL_SHADER(name) name##_Static_Index ps(nullptr, nullptr)
#define DECLARE_DYNAMIC_VERTEX_SHADER(name) name##_Dynamic_Index vd(nullptr)
#define DECLARE_DYNAMIC_PIXEL_SHADER(name) name##_Dynamic_Index pd(nullptr)
#define SET_STATIC_VERTEX_SHADER_COMBO(key,value) vs.Set##key(value)
#define SET_STATIC_PIXEL_SHADER_COMBO(key,value) ps.Set##key(value)
#define SET_DYNAMIC_VERTEX_SHADER_COMBO(key,value) vd.Set##key(value)
#define SET_DYNAMIC_PIXEL_SHADER_COMBO(key,value) pd.Set##key(value)

int main() {
    int family;
    while (std::cin >> family) {
        try {
            switch (family) {
#include "selectors.inc"
            default: return 2;
            }
        } catch (const std::out_of_range &error) {
            std::cout << "rejected " << error.what() << '\n';
        }
    }
    return std::cin.eof() ? 0 : 1;
}
