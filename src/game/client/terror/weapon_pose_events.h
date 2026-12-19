// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "cl_animevent.h"
#include "eventlist.h"
#include "engine/ienginesound.h"
#include "soundemittersystem/isoundemittersystembase.h"
#include "weapon_pose_events_rules.h"

extern ISoundEmitterSystemBase *soundemitterbase;

namespace weapon_pose {
struct InspectSound {
    char key[64], wave[MAX_PATH];
    float gain;
};
const InspectSound *FindInspectSound(const char *key);
struct InspectEvents {
    int played=0;
    void Reset() {
        for (int &id : voices) {
            if (id > 0 && enginesound) enginesound->StopSoundByGuid(id);
            id = 0;
        }
        lastSequence = -1;
        lastCycle = -1.f;
    }

    void Update(C_TerrorViewModel *vm, int sequence, float cycle, float loopStart, float loopEnd) {
        if (!vm || sequence < 0 || !(cycle >= 0 && cycle <= 1)) { Reset(); return; }
        if (lastSequence == sequence && lastCycle == cycle) return;
        const event_detail::Window window{lastSequence == sequence ? lastCycle : -1.f, cycle, loopStart, loopEnd};
        lastSequence = sequence;
        lastCycle = cycle;
        if (!enginesound || !soundemitterbase) return;

        // Keep model pointers inside the cache guard. Never call FireEvent on an
        // inspect sequence, even if its author also supplied particles or scripts.
        char keys[4][64];
        int count = 0;
        {
            MDLCACHE_CRITICAL_SECTION();
            auto *hdr = vm->GetModelPtr();
            if (!hdr || !hdr->IsValid() || !hdr->SequencesAvailable() || sequence >= hdr->GetNumSeq()) return;
            const auto *owner = hdr->pSeqStudioHdr(sequence);
            const auto &desc = hdr->pSeqdesc(sequence);
            if (!owner || desc.eventindex <= 0 || desc.numevents <= 0 || desc.numevents > 512) return;
            const auto offset = reinterpret_cast<const char *>(&desc) - reinterpret_cast<const char *>(owner);
            if (offset < 0 || offset + desc.eventindex + desc.numevents * int(sizeof(mstudioevent_t)) > owner->length)
                return;
            for (int i = 0; i < desc.numevents && count < 4; ++i) {
                const auto &e = *desc.pEvent(i);
                if (e.event != ((e.type & AE_TYPE_NEWEVENTSYSTEM) ? AE_CL_PLAYSOUND : CL_EVENT_SOUND) ||
                    !window.Crossed(e.cycle) || !memchr(e.options, 0, sizeof(e.options)) ||
                    !event_detail::MechanicalCue(e.options)) continue;
                bool duplicate = false;
                for (int j = 0; j < count; ++j)
                    if (!V_stricmp(keys[j], e.options)) duplicate = true;
                if (!duplicate) V_strncpy(keys[count++], e.options, sizeof(keys[0]));
            }
        }
        for (int i = 0; i < count; ++i) Play(keys[i]);
    }

private:
    int lastSequence = -1;
    float lastCycle = -1.f;
    int voices[4]{};

    void Play(const char *key) {
        const int index = soundemitterbase->GetSoundIndex(key);
        if (!soundemitterbase->IsValidIndex(index)) {
            if (const auto *sound = FindInspectSound(key))
                Emit(sound->wave, sound->gain);
            return;
        }
        // Select the first registered wave and fixed volume without advancing
        // the sound script's random selection, pitch or availability state.
        auto *params = soundemitterbase->InternalGetParametersForSound(index);
        if (!params || params->NumSoundNames() < 1 || params->UsesGenderToken()) return;
        const char *wav = soundemitterbase->GetWaveName(params->GetSoundNames()[0].symbol);
        const float gain = params->GetVolume().start;
        Emit(wav, gain);
    }
    void Emit(const char *wav, float gain) {
        if (!wav || !event_detail::MechanicalWave(wav) || !(gain > 0 && gain <= 1) ||
            enginesound->IsLoopingSound(wav)) return;
        for (int &id : voices) {
            if (id > 0 && enginesound->IsSoundStillPlaying(id)) continue;
            id = enginesound->EmitAmbientSound(wav, gain);
            if (id>0) ++played;
            return;
        }
    }
};
}
