// Local RenderDoc 1.47 replay API. Run outside the game, on locally recorded .rdc files.
#include <cstdio>
#include <cstring>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <stdexcept>
#include <memory>
#include <renderdoc_replay.h>

REPLAY_PROGRAM_MARKER();

namespace fs = std::filesystem;
using Action = ActionDescription;
struct Close {
    template<class T> void operator()(T *p) const { p->Shutdown(); }
};
static void check(ResultDetails result) {
    if (result.code != ResultCode::Succeeded) throw std::runtime_error("RenderDoc error " + std::to_string(unsigned(result.code)));
}
static void flatten(const rdcarray<Action>& actions, std::vector<const Action*>& draws, std::ofstream& index) {
    for (auto& a : actions) {
        if (a.flags & ActionFlags::Drawcall) {
            draws.push_back(&a);
            index << a.eventId << '\t' << a.numIndices << '\t' << a.numInstances << '\n';
        }
        if ((a.flags & ActionFlags::SetMarker) && a.customName.beginsWith("L4D2 ") && !draws.empty())
            index << draws.back()->eventId << "\tmarker\t" << a.customName.c_str() << '\n';
        flatten(a.children, draws, index);
    }
}
static void save(IReplayController *controller, ResourceId id, const std::string& base, bool color) {
    if (id == ResourceId()) return;
    TextureSave desc;
    desc.resourceId = id;
    desc.destType = FileType::DDS;
    check(controller->SaveTexture(desc, (base+".dds").c_str()));
    if (color) {
        desc.destType = FileType::PNG;
        check(controller->SaveTexture(desc, (base+".png").c_str()));
    }
}
static void coverage(IReplayController *controller, unsigned eventId, const fs::path& out) {
    const auto *state = controller->GetD3D11PipelineState();
    if (!state || state->domainShader.resourceId != ResourceId() ||
        state->geometryShader.resourceId != ResourceId() || state->rasterizer.viewports.empty())
        throw std::runtime_error("Coverage needs a D3D11 vertex-to-pixel draw");
    const auto& view = state->rasterizer.viewports[0];
    const auto& raster = state->rasterizer.state;
    const auto& ds = state->outputMerger.depthStencilState;
    const bool depthTest = ds.depthEnable && ds.depthFunction == CompareFunction::LessEqual &&
        !ds.stencilEnable && !raster.depthBias && !raster.slopeScaledDepthBias &&
        view.minDepth == 0 && view.maxDepth == 1;
    const bool depthClip = raster.depthClip;
    const Viewport viewport = view;
    const auto mesh = controller->GetPostVSData(0, 0, MeshDataStage::VSOut);
    if (!mesh.unproject || !mesh.numIndices || mesh.vertexByteStride < 16 ||
        mesh.vertexResourceId == ResourceId() || mesh.indexByteStride > 4)
        throw std::runtime_error("Expected post-VS geometry with float4 clip position");
    const auto vertices = controller->GetBufferData(mesh.vertexResourceId, mesh.vertexByteOffset, 0);
    const bool indexed = mesh.indexResourceId != ResourceId();
    const auto indices = indexed ? controller->GetBufferData(mesh.indexResourceId,
        mesh.indexByteOffset, uint64_t(mesh.numIndices)*mesh.indexByteStride) : bytebuf();
    if (indexed && (!mesh.indexByteStride || indices.size() < uint64_t(mesh.numIndices)*mesh.indexByteStride))
        throw std::runtime_error("Incomplete post-VS indices");
    std::ofstream stream(out/"coverage.tsv");
    stream.exceptions(std::ios::failbit | std::ios::badbit);
    stream.precision(9);
    stream << "event\t" << eventId << '\n';
    stream << "viewport\t" << viewport.x << '\t' << viewport.y << '\t' << viewport.width << '\t'
           << viewport.height << '\n';
    stream << "depthTest\t" << depthTest << "\ndepthClip\t" << depthClip << '\n';
    for (uint32_t i = 0; i < mesh.numIndices; ++i) {
        uint32_t index = 0;
        if (indexed)
            std::memcpy(&index, indices.data()+size_t(i)*mesh.indexByteStride, mesh.indexByteStride);
        const int64_t vertex = indexed ? int64_t(index)+mesh.baseVertex : i;
        if (vertex < 0 || uint64_t(vertex)*mesh.vertexByteStride+16 > vertices.size())
            throw std::runtime_error("Invalid post-VS vertex index");
        float clip[4];
        std::memcpy(clip, vertices.data()+vertex*mesh.vertexByteStride, sizeof(clip));
        stream << "clip\t" << vertex;
        for (float v : clip) stream << '\t' << v;
        stream << '\n';
    }
    for (const auto& result : controller->FetchCounters({GPUCounter::RasterizedPrimitives,
             GPUCounter::PSInvocations, GPUCounter::SamplesPassed})) {
        if (result.eventId != eventId) continue;
        const char *name = result.counter == GPUCounter::RasterizedPrimitives ? "rasterized" :
                           result.counter == GPUCounter::PSInvocations ? "ps" : "passed";
        stream << name << '\t' << result.value.u64 << '\n';
    }
}
static void replay(const char *file, const char *out, unsigned start, unsigned end, bool frame, bool diagnostic,
                   const unsigned *pixel) {
    if (!fs::create_directories(out)) throw std::runtime_error("Use a new output directory");
    std::unique_ptr<ICaptureFile, Close> cap(RENDERDOC_OpenCaptureFile());
    check(cap->OpenFile(file, "rdc", nullptr));
    auto result = cap->OpenCapture(ReplayOptions());
    check(result.first);
    std::unique_ptr<IReplayController, Close> controller(result.second);
    std::vector<const Action*> draws;
    std::ofstream index(fs::path(out)/"draws.tsv");
    index.exceptions(std::ios::failbit|std::ios::badbit);
    flatten(controller->GetRootActions(), draws, index);
    if (draws.empty()) throw std::runtime_error("Capture contains no draw");
    if (frame) { start = draws.front()->eventId; end = draws.back()->eventId; }
    else if (!start) start = end = draws.back()->eventId;
    auto action = [&](unsigned id) -> const Action& {
        for (auto a : draws) if (a->eventId == id) return *a;
        throw std::runtime_error("Expected draw event ID, see draws.tsv");
    };
    const Action& first = action(start);
    const Action& last = action(end);
    if (start>end) throw std::runtime_error("Reversed pass");
    // SetFrameEvent replays prior commands, including clears, resource writes
    // and earlier passes. Do not try to recreate state from a single draw.
    auto output = [&](unsigned id, const Action& target, const char *phase) {
        controller->SetFrameEvent(id, true);
        std::string prefix = std::string(out)+"/"+phase;
        bool found = false;
        for (int i=0;i<8;++i) if (target.outputs[i] != ResourceId()) {
            save(controller.get(),target.outputs[i],prefix+"-color"+std::to_string(i),true);
            found = true;
        }
        save(controller.get(),target.depthOut,prefix+"-depth",false);
        if (!found && target.depthOut==ResourceId()) throw std::runtime_error("No draw outputs");
    };
    output(start-1,first,"before");
    output(end,last,"after");
    // Read the actual SRVs at the selected draw, including resources built
    // by earlier passes. Full-frame export keeps its original output set.
    if (!frame && start == end) {
        const auto *state = controller->GetD3D11PipelineState();
        const auto *ps = state ? state->pixelShader.reflection : nullptr;
        for (const auto &access : controller->GetDescriptorAccess()) {
            if (!ps || access.stage != ShaderStage::Pixel || access.staticallyUnused ||
                access.type != DescriptorType::Image ||
                access.index >= ps->readOnlyResources.size()) continue;
            const auto &binding = ps->readOnlyResources[access.index];
            const auto slot = binding.fixedBindNumber + access.arrayElement;
            auto views = controller->GetDescriptors(access.descriptorStore, {DescriptorRange(access)});
            if (views.size() != 1 || views[0].resource == ResourceId()) continue;
            if (binding.textureType == TextureType::Texture2D)
                save(controller.get(), views[0].resource, std::string(out)+"/input-t"+std::to_string(slot), false);
        }
    }
    if (diagnostic) {
        if ((first.flags & ActionFlags::Instanced) && first.numInstances != 1)
            throw std::runtime_error("Coverage needs a single instance");
        coverage(controller.get(), start, out);
    }
    if (pixel) {
        const auto target = first.outputs[0];
        if (target == ResourceId()) throw std::runtime_error("Expected color target");
        TextureDescription desc{};
        for (const auto& texture : controller->GetTextures())
            if (texture.resourceId == target) desc = texture;
        if (pixel[0] >= desc.width || pixel[1] >= desc.height || desc.msSamp > 1 || desc.arraysize != 1)
            throw std::runtime_error("Expected an in-bounds single-sample pixel");
        for (const auto& mod : controller->PixelHistory(target, pixel[0], pixel[1], {}, CompType::Typeless)) {
            if (mod.eventId != start) continue;
            index << "pixel\t" << start << '\t' << pixel[0] << '\t' << pixel[1]
                  << "\tdiscard=" << mod.shaderDiscarded << "\tdepthFail=" << mod.depthTestFailed
                  << "\tculled=" << mod.backfaceCulled << '\n';
        }
    }
    index << "range\t" << start << '\t' << end << '\n';
    index.close();
    printf("%s: %zu draws, replayed through %u..%u\n",file,draws.size(),start,end);
}
int main(int argc,char **argv) {
    const bool history = argc==7 && std::string(argv[4])=="--pixel";
    if (argc<3 || (argc>5 && !history)) return 1;
    RENDERDOC_InitialiseReplay(GlobalEnvironment(), {});
    int rc=0;
    try {
        auto number = [](const char *arg, bool allowZero = false) {
            unsigned value{};
            const char *end = arg + std::strlen(arg);
            auto r = std::from_chars(arg, end, value);
            if (r.ec!=std::errc() || r.ptr!=end || (!value && !allowZero))
                throw std::runtime_error("Invalid argument");
            return value;
        };
        const bool frame = argc==4 && std::string(argv[3])=="--frame";
        const bool diagnostic = argc==5 && std::string(argv[4])=="--coverage";
        const unsigned start = argc>=4 && !frame ? number(argv[3]) : 0;
        const unsigned end = argc==5 && !diagnostic ? number(argv[4]) : start;
        unsigned pixel[2]{};
        if (history) {
            pixel[0] = number(argv[5], true);
            pixel[1] = number(argv[6], true);
        }
        replay(argv[1],argv[2],start,end,frame,diagnostic,history?pixel:nullptr);
    } catch(const std::exception& ex) {
        fprintf(stderr,"%s\n",ex.what());
        rc=1;
    }
    RENDERDOC_ShutdownReplay();
    return rc;
}
