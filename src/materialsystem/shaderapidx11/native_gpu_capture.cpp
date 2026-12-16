// Optional local development build. Do not load from GAME or ship the SDK.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <renderdoc_app.h>
#include "tier0/icommandline.h"
#include "tier0/dbg.h"
namespace DX11
{
namespace
{
RENDERDOC_API_1_4_0 *api;
unsigned long long first;
int remaining;
bool active;
}
void LoadGpuCapture()
{
    auto *args = CommandLine();
    if ( api || !args->FindParm("-localbaseline") || !args->FindParm("-insecure") ||
         !args->FindParm("-rendercapture") || !args->FindParm("-capturegpu") ) return;
    int start = args->ParmValue("-capturestart", 1);
    int count = args->ParmValue("-captureframes", 1);
    if ( start < 1 || count < 1 || count > 8 )
    {
        Warning("GPU capture requires a positive start and 1 to 8 frames.\n");
        return;
    }
    HMODULE lib = LoadLibraryExW(LAB_RENDERDOC_DLL, nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto get = lib ? reinterpret_cast<pRENDERDOC_GetAPI>(GetProcAddress(lib, "RENDERDOC_GetAPI")) : nullptr;
    if ( !get || !get(eRENDERDOC_API_Version_1_4_0, reinterpret_cast<void**>(&api)) || !api )
    {
        api = nullptr;
        Warning("RenderDoc app API unavailable.\n");
        return;
    }
    api->SetCaptureKeys(nullptr, 0);
    // The blitter reuses deferred contexts across frame boundaries.
    api->SetCaptureOptionU32(eRENDERDOC_Option_CaptureAllCmdLists, 1);
    api->MaskOverlayBits(0, 0);
    api->SetCaptureFilePathTemplate("renderlab");
    first = start;
    remaining = count;
}
void BeginGpuCapture( ID3D11Device *device, unsigned long long frame )
{
    if ( !api || !device || !remaining || frame < first || active || api->IsFrameCapturing() ) return;
    --remaining;
    api->StartFrameCapture(device, nullptr);
    active = api->IsFrameCapturing() != 0;
    if ( !active ) Warning("GPU capture could not start at %llu.\n", frame);
}
void EndGpuCapture( ID3D11Device *device, unsigned long long frame )
{
    if ( !active ) return;
    active = false;
    if ( !api->EndFrameCapture(device, nullptr) )
        Warning("GPU capture failed at %llu.\n", frame);
    else Msg("GPU capture completed at %llu.\n", frame);
}
}
