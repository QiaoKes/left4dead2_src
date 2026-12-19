// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string>
#include <string_view>

namespace ClientConfig {
inline constexpr char CloudKey[] = "cfg/config_x64.cfg";
inline constexpr int MaxConfigBytes = 1024 * 1024;

enum class Action { Keep, Download, Conflict };

// An empty snapshot means absent. Read errors must never reach this decision.
constexpr Action Compare(std::string_view local, std::string_view remote, std::string_view base)
{
    if (remote.empty() || remote == local || (remote == base && !local.empty()))
        return Action::Keep;
    if (local.empty() || local == base)
        return Action::Download;
    return Action::Conflict;
}

inline bool Generated(std::string_view data)
{
    return data.size() <= MaxConfigBytes && data.starts_with("unbindall\n") &&
        data.ends_with('\n') && data.find('\0') == data.npos && data.find("\nbind ") != data.npos;
}

// The engine archives the most recent server password. Keep it on this PC.
inline std::string PublicSettings(std::string_view text, std::string *privateLines = nullptr)
{
    std::string result;
    while (!text.empty()) {
        const auto end = text.find('\n');
        const auto line = text.substr(0, end == text.npos ? text.size() : end + 1);
        if (line.starts_with("password ") || line.starts_with("rcon_password ") || line.starts_with("sv_password ")) {
            if (privateLines) privateLines->append(line);
        } else {
            result.append(line);
        }
        text.remove_prefix(line.size());
    }
    return result;
}
}
