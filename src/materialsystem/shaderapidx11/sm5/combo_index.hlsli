#ifndef SOURCE_COMBO_INDEX_INCLUDED
#define SOURCE_COMBO_INDEX_INCLUDED
// Source GetIndex() static and dynamic values added before any DXBC sharing.
cbuffer SourceComboIndex : register(b6)
{
    uint packedCombo;
    uint3 comboPadding;
};
#endif
