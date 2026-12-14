// PC dxsupport.cfg semantics from shaderapidx9/shaderdevicebase.cpp at 491f7e1.
#include "native_support.h"
#include <cstdlib>
#include "tier0/icommandline.h"
#include "tier1/KeyValues.h"
#include "../shaderapidx9/hardwareconfig.h"

namespace DX11
{
namespace
{
int HexValue( KeyValues *group, const char *key )
{
    const char *text = group->GetString( key, nullptr );
    if ( !text ) return -1;
    char *end = nullptr;
    const long value = std::strtol( text, &end, 16 );
    return end == text ? -1 : static_cast<int>( value );
}

KeyValues *FindCard( KeyValues *root, const MaterialAdapterInfo_t &info )
{
    const int vendor = static_cast<int>( info.m_VendorID );
    const int device = static_cast<int>( info.m_DeviceID );
    for ( auto *group = root->GetFirstSubKey(); group; group = group->GetNextKey() )
    {
        const int id = HexValue( group, "VendorID" );
        const int first = HexValue( group, "MinDeviceID" );
        const int last = HexValue( group, "MaxDeviceID" );
        if ( id == vendor && device >= first && device <= last )
            return group;
    }
    return nullptr;
}

bool ReadFlag( KeyValues *group, const char *key, bool current )
{
    const int value = group->GetInt( key, -1 );
    return value == -1 ? current : value != 0;
}

void ApplyGroup( KeyValues *group, HardwareCaps_t &caps )
{
    if ( !group ) return;
    // The command-line override only takes effect when DX9 applies a group.
    caps.m_UseFastClipping = CommandLine()->FindParm( "-arbmode" ) ||
        CommandLine()->CheckParm( "-nouserclip" ) ||
        ReadFlag( group, "setting.NoUserClipPlanes", caps.m_UseFastClipping );
    caps.m_bNeedsATICentroidHack = ReadFlag( group, "setting.CentroidHack", caps.m_bNeedsATICentroidHack );
    caps.m_bDisableShaderOptimizations = ReadFlag( group, "setting.DisableShaderOptimizations", caps.m_bDisableShaderOptimizations );
    caps.m_bPreferZPrepass = ReadFlag( group, "setting.PreferZPrepass", caps.m_bPreferZPrepass );
    caps.m_bSuppressPixelShaderCentroidHackFixup = ReadFlag( group, "setting.SuppressPixelShaderCentroidHackFixup",
                                                          caps.m_bSuppressPixelShaderCentroidHackFixup );
    caps.m_bPreferTexturesInHWMemory = ReadFlag( group, "setting.PreferTexturesInHWMemory", caps.m_bPreferTexturesInHWMemory );
    caps.m_bPreferHardwareSync = ReadFlag( group, "setting.PreferHardwareSync", caps.m_bPreferHardwareSync );
    caps.m_bUnsupported = ReadFlag( group, "setting.Unsupported", caps.m_bUnsupported );
}
}

void ApplyAdapterLevels( KeyValues *root, MaterialAdapterInfo_t &info )
{
    if ( !root ) return;
    auto *card = FindCard( root, info );
    if ( !card ) return;

    const int maximum = card->GetInt( "setting.MaxDXLevel", 0 );
    if ( maximum ) info.m_nMaxDXSupportLevel = maximum;
    const int minimum = card->GetInt( "setting.MinDXLevel", 0 );
    if ( minimum && minimum <= info.m_nMaxDXSupportLevel ) info.m_nMinDXSupportLevel = minimum;
    const int preferred = card->GetInt( "setting.DXLevel", 0 );
    info.m_nDXSupportLevel = preferred ? preferred : info.m_nMaxDXSupportLevel;
}

void ApplyHardwareOverrides( KeyValues *root, HardwareCaps_t &caps, int level )
{
    if ( !root ) return;
    KeyValues *levelGroup = nullptr;
    KeyValues *vendorGroup = nullptr;
    for ( auto *group = root->GetFirstSubKey(); group; group = group->GetNextKey() )
    {
        const int groupLevel = group->GetInt( "name", 0 );
        // GetString converts numeric KeyValues in place, even on nonmatching levels.
        const int vendor = HexValue( group, "VendorID" );
        if ( groupLevel != level ) continue;
        // The first level match may itself be vendor-specific.
        if ( !levelGroup ) levelGroup = group;
        if ( vendor == static_cast<int>( caps.m_VendorID ) )
        {
            vendorGroup = group;
            break;
        }
    }
    auto *card = FindCard( root, caps );
    ApplyGroup( levelGroup, caps );
    ApplyGroup( card, caps );
    // DX9 skips the vendor-level override for narrow ranges AND missing cards.
    if ( card && HexValue( card, "MinDeviceID" ) == 0 && HexValue( card, "MaxDeviceID" ) == 0xffff )
        ApplyGroup( vendorGroup, caps );
}
}
