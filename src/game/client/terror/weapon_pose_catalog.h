// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "studio.h"
#include "tier1/KeyValues.h"
#include "tier1/utlvector.h"
#include "weapon_pose_catalog_rules.h"

namespace weapon_pose {
namespace catalog_detail {
inline void ReadLookAt(const mstudioseqdesc_t &desc, const studiohdr_t *owner, Sequence &result) {
    // Read sequence-local metadata only. Never follow file directives in a model.
    if (!owner || desc.keyvalueindex <= 0 || desc.keyvaluesize <= 0 || desc.keyvaluesize > 16384) return;
    const auto offset = reinterpret_cast<const char *>(&desc) - reinterpret_cast<const char *>(owner);
    if (offset < 0 || offset + desc.keyvalueindex + desc.keyvaluesize > owner->length) return;
    CUtlVector<char> buffer;
    buffer.SetCount(desc.keyvaluesize + 1);
    char *text = buffer.Base();
    V_memcpy(text, desc.KeyValueText(), desc.keyvaluesize);
    text[desc.keyvaluesize] = 0;
    if (!V_stristr(text, "l4n_lookat") || V_stristr(text, "#include") || V_stristr(text, "#base")) return;
    KeyValues::AutoDelete keys("sequence");
    if (!keys->LoadFromBuffer("weapon sequence", text)) return;
    for (KeyValues *kv = keys; kv; kv = kv->GetNextKey()) {
        auto *block = Equal(kv->GetName(), "l4n_lookat") ? kv : kv->FindKey("l4n_lookat");
        if (!block || block->GetDataType() != KeyValues::TYPE_NONE) continue;
        result.lookAt = true;
        auto number = [block](const char *key) {
            const auto type = block->GetDataType(key);
            return type == KeyValues::TYPE_FLOAT || type == KeyValues::TYPE_INT
                ? block->GetFloat(key) : -1.f;
        };
        result.loopStart = number("loop_start");
        result.loopEnd = number("loop_end");
        return;
    }
}
} // namespace catalog_detail

// Call on model changes, outside bone evaluation. Merged indices include external
// animation models. The persistent catalog retains only indices and cycle bounds.
inline void BuildCatalog(CStudioHdr *hdr, Catalog &out) {
    if (!hdr || !hdr->IsValid() || !hdr->SequencesAvailable()) {
        out = Catalog{};
        return;
    }
    const int size = hdr->GetNumSeq();
    CUtlVector<Sequence> rows;
    rows.EnsureCapacity(size);
    for (int i = 0; i < size; ++i) {
        const auto &desc = hdr->pSeqdesc(i);
        Sequence row{desc.szlabelindex ? desc.pszLabel() : "",
                     desc.szactivitynameindex ? desc.pszActivityName() : "",
                     (desc.flags & STUDIO_LOOPING) != 0};
        if (desc.keyvaluesize > 0) catalog_detail::ReadLookAt(desc, hdr->pSeqStudioHdr(i), row);
        rows.AddToTail(row);
    }
    BuildCatalogRules(size, [&rows](int i) { return rows[i]; }, out);
}
} // namespace weapon_pose
