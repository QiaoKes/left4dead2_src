// SPDX-License-Identifier: GPL-3.0-only
#include "config_sync.h"
#include "winlite.h"
#include "filesystem.h"
#include "filesystem_engine.h"
#include "tier0/icommandline.h"
#include "cl_steamauth.h"
#include "client_config.h"

namespace ClientConfig {
namespace {
constexpr char Baseline[] = "cfg/config_x64.sync.bak";
constexpr char Conflict[] = "cfg/config_x64.cloud.bak";
std::string initialCloud;
unsigned owner = 0;

ISteamRemoteStorage *Storage(unsigned &account)
{
    auto &client = Steam3Client();
    auto *user = client.SteamUser();
    auto *utils = client.SteamUtils();
    auto *storage = client.SteamRemoteStorage();
    if (!user || !utils || utils->GetAppID() != 550 || !user->BLoggedOn() || !storage ||
        !storage->IsCloudEnabledForAccount() || !storage->IsCloudEnabledForApp())
        return nullptr;
    account = user->GetSteamID().GetAccountID();
    return account ? storage : nullptr;
}

bool ReadRemote(ISteamRemoteStorage &storage, std::string &data)
{
    data.clear();
    if (!storage.FileExists(CloudKey)) return true;
    const int n = storage.GetFileSize(CloudKey);
    if (n <= 0 || n > MaxConfigBytes) return false;
    data.resize(n);
    return storage.FileRead(CloudKey, data.data(), n) == n && Generated(data) && PublicSettings(data) == data;
}

bool ReadLocal(const char *path, std::string &data)
{
    data.clear();
    if (!g_pFileSystem->FileExists(path, "MOD")) return true;
    auto f = g_pFileSystem->Open(path, "rb", "MOD");
    if (!f) return false;
    const int n = g_pFileSystem->Size(f);
    const bool valid = n > 0 && n <= MaxConfigBytes + 32;
    if (valid) data.resize(n);
    const bool ok = valid && g_pFileSystem->Read(data.data(), n, f) == n;
    g_pFileSystem->Close(f);
    return ok;
}

// Stage beside the destination so a failed download never truncates the local file.
bool Replace(const char *path, const std::string &data)
{
    const auto tmp = std::string(path) + ".tmp";
    g_pFileSystem->CreateDirHierarchy("cfg", "MOD");
    auto f = g_pFileSystem->Open(tmp.c_str(), "wb", "MOD");
    if (!f) return false;
    const int n = int(data.size());
    const bool wrote = g_pFileSystem->Write(data.data(), n, f) == n;
    g_pFileSystem->Close(f);
    char full[MAX_PATH];
    if (wrote && g_pFileSystem->RelativePathToFullPath(tmp.c_str(), "MOD", full, sizeof(full))) {
        std::string target(full);
        if (target.ends_with(".tmp")) {
            target.resize(target.size()-4);
            if (MoveFileExA(full, target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                return true;
        }
    }
    g_pFileSystem->RemoveFile(tmp.c_str(), "MOD");
    return false;
}
}

void BeginSync()
{
    owner = 0;
    for (auto arg : {"-localbaseline", "-testscript", "-testworkshop", "-dedicated", "-autoconfig", "-noconfigcloud"})
        if (CommandLine()->FindParm(arg)) return;
    unsigned account;
    auto *storage = Storage(account);
    if (!storage) return;
    std::string local, base, privateLines;
    if (!ReadLocal(CloudKey, local) || !ReadLocal(Baseline, base) || !ReadRemote(*storage, initialCloud)) {
        Warning("[Config] Cannot read x64 sync state. Using local settings.\n");
        return;
    }
    const auto prefix = std::to_string(account) + "\n";
    if (!base.empty()) {
        if (!base.starts_with(prefix)) {
            Warning("[Config] Different Steam account. Keeping x64 settings local.\n");
            return;
        }
        base.erase(0, prefix.size());
    }
    local = PublicSettings(local, &privateLines);
    switch (Compare(local, initialCloud, base)) {
    case Action::Conflict:
        if (Replace(Conflict, initialCloud))
            Warning("[Config] Both copies changed. Sync paused. Cloud copy: cfg/config_x64.cloud.bak\n");
        else
            Warning("[Config] Could not back up cloud conflict. Sync paused.\n");
        return;
    case Action::Download:
        if (!Replace(CloudKey, initialCloud + privateLines)) {
            Warning("[Config] Cannot install cloud settings. Sync paused.\n");
            return;
        }
        Msg("[Config] Restored %s from Steam Cloud.\n", CloudKey);
        break;
    case Action::Keep:
        break;
    }
    if (initialCloud != base && !Replace(Baseline, prefix + initialCloud)) {
        Warning("[Config] Cannot record sync state. Sync paused.\n");
        return;
    }
    owner = account;
    Msg("[Config] Steam Cloud active for %s.\n", CloudKey);
}

void FinishSync()
{
    if (!owner) return;
    unsigned account;
    auto *storage = Storage(account);
    if (!storage || account != owner) return;
    g_pFileSystem->AsyncFinishAllWrites();
    std::string local, remote;
    if (!ReadLocal(CloudKey, local) || !Generated(local)) return;
    local = PublicSettings(local);
    if (local == initialCloud) return;
    if (!ReadRemote(*storage, remote) || remote != initialCloud) {
        Warning("[Config] Cloud changed during play or is unavailable. Kept local settings.\n");
        return;
    }
    if (!storage->FileWrite(CloudKey, local.data(), int(local.size()))) {
        Warning("[Config] Steam Cloud write failed. Kept local settings.\n");
        return;
    }
    Msg("[Config] Submitted %s to Steam Cloud.\n", CloudKey);
    if (!Replace(Baseline, std::to_string(account) + "\n" + local))
        Warning("[Config] Could not record x64 sync state.\n");
}
}
