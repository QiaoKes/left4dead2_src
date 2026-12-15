// Local RenderDoc 1.47 replay API. Run outside the game, on locally recorded .rdc files.
#include <cstdio>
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
static void replay(const char *file, const char *out, unsigned start, unsigned end, bool frame) {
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
    index << "range\t" << start << '\t' << end << '\n';
    index.close();
    printf("%s: %zu draws, replayed through %u..%u\n",file,draws.size(),start,end);
}
int main(int argc,char **argv) {
    if (argc<3 || argc>5) return 1;
    RENDERDOC_InitialiseReplay(GlobalEnvironment(), {});
    int rc=0;
    try {
        unsigned ids[2]{};
        const bool frame = argc==4 && std::string(argv[3])=="--frame";
        for(int i=3;!frame && i<argc;i++) {
            std::string s=argv[i];
            auto r=std::from_chars(s.data(),s.data()+s.size(),ids[i-3]);
            if (r.ec!=std::errc() || r.ptr!=s.data()+s.size() || !ids[i-3]) throw std::runtime_error("Invalid draw event");
        }
        replay(argv[1],argv[2],ids[0],argc==5?ids[1]:ids[0],frame);
    } catch(const std::exception& ex) {
        fprintf(stderr,"%s\n",ex.what());
        rc=1;
    }
    RENDERDOC_ShutdownReplay();
    return rc;
}
