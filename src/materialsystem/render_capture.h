#pragma once
// Diagnostic build only. No runtime DLL dependency, no commands or shader
// compilation; the rendering thread owns the capture for the lifetime of the DLL.
#include <cstdio>
#include <cstring>
#include "tier0/icommandline.h"
#include "tier0/dbg.h"
#include "tier1/convar.h"

namespace RenderCapture
{
// Sample only at frame boundaries. A camera script can arm both JSONL and
// GPU recording after loading, irrespective of each backend's startup time.
extern ConVar ready;
inline bool armed = false;
inline bool FrameReady()
{
    static const bool wait = CommandLine()->FindParm("-capturewait") != 0;
    armed = !wait || ready.GetBool();
    return armed;
}
struct Program { const char *name = ""; int fixed = 0, dynamic = 0; };
struct Texture { const char *name = ""; int width = 0, height = 0; };
struct Sampler
{
    int format = -1;
    int u = 0, v = 0, w = 0;
    int minFilter = 0, magFilter = 0, mipFilter = 0, anisotropy = 1;
};
struct Draw
{
    Program vs, ps;
    Texture textures[16]{};
    Sampler samplers[16]{};
    const char *material = "", *target = "", *depth = "";
    int pass = 0, passes = 0, primitive = 0, vertices = 0, indices = 0, base = 0, first = 0;
    unsigned long long format = 0;
    int x = 0, y = 0, width = 0, height = 0;
    int scissor[4]{}, stencil[7]{};
    bool scissored = false, stenciled = false;
    int depthFunc = 0, bias = 0, alphaFunc = 0, alphaRef = 0, writeMask = 0;
    bool depthWrite = false, cull = false, srgbWrite = false;
    unsigned samplerMask = 0, srgbRead = 0;
    int blend[6]{};
    const void *vc = nullptr, *pc = nullptr;
    int vcCount = 0, pcCount = 0;

    template<class S> void Stencil( const S &s )
    {
        if ( !s.m_bEnable ) return;
        stenciled = true;
        stencil[0] = s.m_CompareFunc;
        stencil[1] = s.m_FailOp;
        stencil[2] = s.m_ZFailOp;
        stencil[3] = s.m_PassOp;
        stencil[4] = s.m_nReferenceValue & 255;
        stencil[5] = s.m_nTestMask & 255;
        stencil[6] = s.m_nWriteMask & 255;
    }
};

#ifdef SHADERAPIDX9
inline constexpr const char *Backend = "dx9";
inline Program currentVS, currentPS;
inline int currentPass, currentPasses;
inline int target = -1, depth = -1;
struct Geometry;
void RecordMesh( int primitive, int vertices, int indices, int base, int first, unsigned long long format,
                 const Geometry *geometry = nullptr );
#else
inline constexpr const char *Backend = "dx11";
#endif

struct Ticket
{
    unsigned long long frame = 0;
    unsigned draw = 0;
    FILE *file = nullptr;
    explicit operator bool() const { return file != nullptr; }
};

struct Capture
{
    FILE *file = nullptr;
    unsigned long long start = 0, last = 0;
    int frames = 0, limit = 0;
    unsigned ordinal = 0, count = 0;
    const char *filter = nullptr;
    Capture()
    {
        auto *args = CommandLine();
        if ( !args->FindParm("-localbaseline") || !args->FindParm("-insecure") || !args->FindParm("-rendercapture") )
            return;
        int requested = args->ParmValue("-capturestart", 0);
        frames = args->ParmValue("-captureframes", 1);
        limit = args->ParmValue("-capturedraws", 256);
        filter = args->ParmValue("-capturematerial", "");
        if ( requested < 0 || frames < 1 || frames > 120 || limit < 1 || limit > 4096 )
        {
            Warning("Render capture: invalid frame or draw budget.\n");
            return;
        }
        start = requested;
        char path[48];
        std::snprintf(path, sizeof(path), "render-%s.jsonl", Backend);
        file = std::fopen(path, "wb");
        if ( !file ) Warning("Render capture: cannot open %s.\n", path);
    }
    ~Capture() { if ( file ) std::fclose(file); }
};

inline Ticket Begin( unsigned long long frame, const char *name )
{
    static Capture c;
    if ( !armed || !c.file || frame < c.start || !name ) return {};
    if ( c.last != frame ) { c.last = frame; c.ordinal = 0; }
    unsigned draw = c.ordinal++;
    if ( !std::strstr(name, c.filter) ) return {};
    // Begin the window on the first matching draw, so a map material can
    // trigger capture independently of loading duration and frame rate.
    static const unsigned long long first = frame;
    if ( frame < first || frame - first >= unsigned(c.frames) ) return {};
    if ( c.count >= unsigned(c.limit) )
    {
        if ( c.count == unsigned(c.limit) ) Warning("Render capture: draw budget exceeded.\n");
        c.count = unsigned(c.limit) + 1;
        return {};
    }
    ++c.count;
    return {frame, draw, c.file};
}

inline void String( FILE *f, const char *text )
{
    std::fputc('"', f);
    if ( text )
        for ( const unsigned char *p = reinterpret_cast<const unsigned char *>(text); *p; ++p )
            if ( *p < 32 || *p >= 127 || *p == '"' || *p == '\\' ) std::fprintf(f, "\\u%04x", unsigned(*p));
            else std::fputc(*p, f);
    std::fputc('"', f);
}

inline void ProgramKey( FILE *f, const Program &p )
{
    std::fputc('[', f);
    String(f, p.name);
    std::fprintf(f, ",%d,%d]", p.fixed, p.dynamic < 0 ? 0 : p.dynamic);
}

inline void Constants( FILE *f, const void *data, int count )
{
    // Hex little-endian float4. Preserve every bit, including NaNs.
    const auto *p = static_cast<const unsigned char *>(data);
    char encoded[8192];
    if ( !p || count < 0 ) count = 0;
    if ( count > 256 ) count = 256;
    constexpr char digits[] = "0123456789abcdef";
    for ( int i = 0; i < count * 16; ++i )
    {
        encoded[2*i] = digits[p[i] >> 4];
        encoded[2*i+1] = digits[p[i] & 15];
    }
    std::fwrite(encoded, 32, count, f);
}

template<typename Extra>
inline void Write( Ticket t, const Draw &d, Extra extra )
{
    FILE *f = t.file;
    std::fprintf(f, "{\"version\":1,\"api\":\"%s\",\"frame\":%llu,\"draw\":%u,\"material\":", Backend, t.frame, t.draw);
    String(f, d.material);
    std::fprintf(f, ",\"pass\":%d,\"passes\":%d,\"vs\":", d.pass, d.passes);
    ProgramKey(f,d.vs);
    std::fputs(",\"ps\":",f);
    ProgramKey(f,d.ps);
    std::fprintf(f, ",\"primitive\":%d,\"format\":\"%llx\",\"vertices\":%d,\"indices\":%d,\"base\":%d,\"first\":%d,"
                    "\"viewport\":[%d,%d,%d,%d],\"target\":", d.primitive,d.format,d.vertices,d.indices,d.base,d.first,
                    d.x,d.y,d.width,d.height);
    String(f,d.target);
    std::fputs(",\"depth\":",f);
    String(f,d.depth);
    std::fprintf(f, ",\"depthFunc\":%d,\"bias\":%d,\"depthWrite\":%d,\"alphaFunc\":%d,\"alphaRef\":%d,"
                    "\"writeMask\":%d,\"cull\":%d,\"srgbWrite\":%d,\"samplerMask\":%u,\"srgbRead\":%u,"
                    "\"blend\":[%d,%d,%d,%d,%d,%d],\"scissor\":[%d,%d,%d,%d,%d],\"stencil\":[%d,%d,%d,%d,%d,%d,%d,%d],"
                    "\"textures\":{", d.depthFunc,d.bias,d.depthWrite,d.alphaFunc,d.alphaRef,d.writeMask,d.cull,
                    d.srgbWrite,d.samplerMask,d.srgbRead,d.blend[0],d.blend[1],d.blend[2],d.blend[3],d.blend[4],d.blend[5],
                    d.scissored,d.scissor[0],d.scissor[1],d.scissor[2],d.scissor[3],
                    d.stenciled,d.stencil[0],d.stencil[1],d.stencil[2],d.stencil[3],d.stencil[4],d.stencil[5],d.stencil[6]);
    bool comma = false;
    for ( int i = 0; i < 16; ++i )
    {
        if ( !(d.samplerMask & (1u << i)) ) continue;
        const auto &s = d.textures[i];
        std::fprintf(f, "%s\"%d\":[", comma ? "," : "", i);
        String(f,s.name);
        std::fprintf(f, ",%d,%d]", s.width,s.height);
        comma = true;
    }
    std::fputs("},\"samplers\":{", f);
    comma = false;
    for ( int i = 0; i < 16; ++i )
    {
        if ( !(d.samplerMask & (1u << i)) ) continue;
        const auto &s = d.samplers[i];
        std::fprintf(f, "%s\"%d\":[%d,%d,%d,%d,%d,%d,%d,%d]", comma ? "," : "", i, s.format,
                     s.u,s.v,s.w,s.minFilter,s.magFilter,s.mipFilter,s.anisotropy);
        comma = true;
    }
    std::fputs("},\"vc\":\"",f);
    Constants(f,d.vc,d.vcCount);
    std::fputs("\",\"pc\":\"",f);
    Constants(f,d.pc,d.pcCount);
    std::fputc('"',f);
    extra(f);
    std::fputs("}\n",f);
    if ( std::fflush(f) || std::ferror(f) ) Warning("Render capture: write failed.\n");
}

inline void Write( Ticket t, const Draw &d )
{
    Write( t, d, []( FILE * ) {} );
}
}
