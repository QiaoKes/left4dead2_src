#include "decoder.h"
#include <array>
#include <vector>
#include <cmath>
#include "avi/ibik.h"
#include "filesystem.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/itexture.h"
#include "tier0/icommandline.h"
#include "tier1/KeyValues.h"
#include "vtf/vtf.h"

namespace
{
// The startup sequence can run before console.log is opened.
template <typename... Args>
void Trace(const char *format, Args... args)
{
    char line[512];
    V_snprintf(line, sizeof(line), format, args...);
    Msg("[BIK] %s\n", line);
    COM_TimestampedLog("[BIK] %s", line);
}

class SourceReader final : public Video::Reader
{
    IFileSystem *fs = nullptr;
    FileHandle_t handle = nullptr;
    int length = 0, position = 0;
    std::vector<uint8_t> cache;
public:
    ~SourceReader() { if (handle) fs->Close(handle); }
    bool Open(IFileSystem *files, const char *path, const char *pathID, bool preload)
    {
        fs = files;
        handle = fs->Open(path, "rb", pathID);
        if (!handle || fs->Size(handle) > INT_MAX) return false;
        length = int(fs->Size(handle));
        if (preload && length <= 64 * 1024 * 1024)
        {
            cache.resize(length);
            if (fs->Read(cache.data(), length, handle) != length) return false;
            fs->Close(handle);
            handle = nullptr;
        }
        return length > 0;
    }
    int64_t Size() const override { return length; }
    int Read(uint8_t *dst, int bytes) override
    {
        if (bytes > length - position) bytes = length - position;
        if (bytes <= 0) return 0;
        if (handle) bytes = fs->Read(dst, bytes, handle);
        else memcpy(dst, cache.data() + position, bytes);
        if (bytes > 0) position += bytes;
        return bytes;
    }
    int64_t Seek(int64_t offset, int origin) override
    {
        if (offset < -int64_t(length) || offset > length) return -1;
        if (origin == SEEK_CUR) offset += position;
        else if (origin == SEEK_END) offset += length;
        else if (origin != SEEK_SET) return -1;
        if (offset < 0 || offset > length) return -1;
        position = int(offset);
        if (handle) fs->Seek(handle, position, FILESYSTEM_SEEK_HEAD);
        return position;
    }
};

class Movie final : public ITextureRegenerator
{
    SourceReader input;
    std::vector<uint8_t> pixels;
    ITexture *texture = nullptr;
    bool trace = CommandLine()->FindParm("-localbaseline") != 0;
    int current = 0;
    double deadline = 0;
public:
    Video::Decoder decoder;
    IMaterial *material = nullptr;
    bool loop = false;

    ~Movie()
    {
        if (texture) texture->SetTextureRegenerator(nullptr);
        if (material)
        {
            material->DecrementReferenceCount();
            material->DeleteIfUnreferenced();
        }
        if (texture)
        {
            texture->DecrementReferenceCount();
            texture->DeleteIfUnreferenced();
        }
    }

    bool Open(IFileSystem *fs, IMaterialSystem *materials, const char *name, const char *path, const char *pathID, int flags)
    {
        loop = (flags & BIK_LOOP) != 0;
        if (!input.Open(fs, path, pathID, (flags & BIK_PRELOAD) != 0) ||
            !decoder.Open(input, !CommandLine()->FindParm("-nosound"))) return false;
        pixels.resize(size_t(decoder.width) * decoder.height * 4 + 64);
        char texName[128];
        V_snprintf(texName, sizeof(texName), "__bik_%s", name);
        texture = materials->CreateProceduralTexture(texName, TEXTURE_GROUP_OTHER, decoder.width, decoder.height,
            IMAGE_FORMAT_BGRA8888, TEXTUREFLAGS_NOMIP | TEXTUREFLAGS_NOLOD | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT);
        if (!texture) return false;
        texture->SetTextureRegenerator(this);
        auto *kv = new KeyValues("UnlitGeneric");
        kv->SetString("$basetexture", texName);
        kv->SetInt("$ignorez", 1);
        kv->SetInt("$nofog", 1);
        kv->SetInt("$nocull", 1);
        material = materials->CreateMaterial(name, kv);
        if (!material || material->IsErrorMaterial()) return false;
        if (trace) Trace("open %s %dx%d frames=%d fps=%.3f tracks=%d loop=%d",
            path, decoder.width, decoder.height, decoder.frames, decoder.fps, decoder.tracks, int(loop));
        return true;
    }

    bool Ready() const { return Plat_FloatTime() >= deadline; }

    bool Update()
    {
        if (current >= decoder.frames)
        {
            if (!loop || !decoder.Rewind()) return false;
            current = 0;
            if (trace) Trace("loop");
        }
        if (!decoder.Next(pixels.data(), true))
        {
            Warning("[BIK] decode failed at frame %d\n", current);
            return false;
        }
        texture->Download();
        double now = Plat_FloatTime();
        if (!deadline || now > deadline + 0.5) deadline = now;
        // The menu polls before Update. The blocking startup path polls after it.
        if (loop || current) deadline += 1.0 / decoder.fps;
        ++current;
        if (trace && (current == 1 || current == 24 || current == decoder.frames))
        {
            unsigned hash = 2166136261u;
            for (size_t i = 0; i < pixels.size() - 64; i += 64) hash = (hash ^ pixels[i]) * 16777619u;
            Trace("frame=%d hash=%08x queued_audio_samples=%llu decoded_audio_samples=%llu",
                current, hash, decoder.audioSamples, decoder.decodedSamples);
        }
        return true;
    }

    void SetFrame(int target)
    {
        if (target < 0 || target >= decoder.frames || !decoder.Rewind()) return;
        current = 0;
        deadline = 0;
        while (current <= target)
        {
            if (!decoder.Next(pixels.data(), false)) return;
            ++current;
        }
        texture->Download();
    }

    void RegenerateTextureBits(ITexture *, IVTFTexture *vtf, Rect_t *) override
    {
        int stride = decoder.width * 4;
        if (vtf->Width() != decoder.width || vtf->Height() != decoder.height || vtf->RowSizeInBytes(0) != stride)
        {
            Warning("[BIK] unexpected texture layout %dx%d stride=%d\n", vtf->Width(), vtf->Height(), vtf->RowSizeInBytes(0));
            return;
        }
        memcpy(vtf->ImageData(), pixels.data(), size_t(stride) * decoder.height);
    }
    void Release() override {} // Owned by the player, detached before destruction.
};

class Player final : public CBaseAppSystem<IBik>
{
    std::array<std::unique_ptr<Movie>, 8> slots;
    IFileSystem *fs = nullptr;
    IMaterialSystem *materials = nullptr;
public:
    bool Connect(CreateInterfaceFn factory) override
    {
        fs = static_cast<IFileSystem *>(factory(FILESYSTEM_INTERFACE_VERSION, nullptr));
        materials = static_cast<IMaterialSystem *>(factory(MATERIAL_SYSTEM_INTERFACE_VERSION, nullptr));
        return fs && materials;
    }
    void Shutdown() override { for (auto &slot : slots) slot.reset(); }
    BIKMaterial_t CreateMaterial(const char *name, const char *path, const char *pathID, int flags) override
    {
        if (!path || !name) return BIKMATERIAL_INVALID;
        for (BIKMaterial_t i = 0; i < slots.size(); ++i)
        {
            if (slots[i]) continue;
            auto movie = std::make_unique<Movie>();
            if (!movie->Open(fs, materials, name, path, pathID, flags))
            {
                Warning("[BIK] unable to open %s\n", path);
                return BIKMATERIAL_INVALID;
            }
            slots[i] = std::move(movie);
            return i;
        }
        return BIKMATERIAL_INVALID;
    }
    void DestroyMaterial(BIKMaterial_t h) override { if (h < slots.size()) slots[h].reset(); }
    bool Update(BIKMaterial_t h) override { return h < slots.size() && slots[h] && slots[h]->Update(); }
    bool ReadyForSwap(BIKMaterial_t h) override
    {
        if (h >= slots.size() || !slots[h] || slots[h]->Ready()) return true;
        if (!slots[h]->loop) ThreadSleep(1);
        return false;
    }
    IMaterial *GetMaterial(BIKMaterial_t h) override { return h < slots.size() && slots[h] ? slots[h]->material : nullptr; }
    void GetTexCoordRange(BIKMaterial_t, float *u, float *v) override { *u = *v = 1.0f; }
    void GetFrameSize(BIKMaterial_t h, int *w, int *t) override
    {
        *w = GetMaterial(h) ? slots[h]->decoder.width : 0;
        *t = GetMaterial(h) ? slots[h]->decoder.height : 0;
    }
    int GetFrameRate(BIKMaterial_t h) override { return GetMaterial(h) ? int(std::round(slots[h]->decoder.fps)) : 0; }
    int GetFrameCount(BIKMaterial_t h) override { return GetMaterial(h) ? slots[h]->decoder.frames : 0; }
    void SetFrame(BIKMaterial_t h, float frame) override { if (GetMaterial(h)) slots[h]->SetFrame(int(frame)); }
    // Legacy audio setup may announce its device. The x64 player owns a separate PCM queue.
    bool SetDirectSoundDevice(void *) override { return true; }
    bool SetMilesSoundDevice(void *) override { return true; }
};
}
EXPOSE_SINGLE_INTERFACE(Player, IBik, BIK_INTERFACE_VERSION)
