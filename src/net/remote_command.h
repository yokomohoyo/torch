#pragma once
// RemoteCommandEvent::process: each tagged argument, from the last back to
// the first, has %1-%9 replaced by the arguments after it
// (NetStringTable::expandString). A '%' before any other character is
// dropped and the character kept; a missing argument expands to nothing.
// Torch carries tags as their text, so the result stays plain text. Each
// result is cut at NetStrings::MaxExpandedText.
#include "sim/net_string_table.h"
#include <string>
#include <vector>

namespace RemoteCommand {

inline std::string expand(const std::string& text, const std::vector<std::string>& args, size_t first) {
    std::string out;
    for (size_t i = 0; i < text.size() && out.size() < NetStrings::MaxExpandedText; ++i) {
        char c = text[i];
        if (c == '%') {
            if (++i >= text.size()) break;
            c = text[i];
            if (c >= '1' && c <= '9') {
                const size_t index = first + (size_t)(c - '1');
                if (index < args.size())
                    out.append(args[index], 0, NetStrings::MaxExpandedText - out.size());
                continue;
            }
        }
        out += c;
    }
    return out;
}

inline void expandTagged(std::vector<std::string>& args, const std::vector<bool>& tagged) {
    for (size_t i = args.size(); i-- > 0;)
        if (i < tagged.size() && tagged[i]) args[i] = expand(args[i], args, i + 1);
}

// RemoteCommandEvent::process as the client runs it: each tagged argument,
// last to first, becomes "\x01<local id> <text with %1-%9 expanded>" (the
// local id of the same text in this process's NetStringTable, referenced by
// `held` until its next trim); the command name is the text of its tag.
inline std::vector<std::string> scriptArguments(const std::vector<std::string>& raw,
                                                const std::vector<bool>& tagged,
                                                NetStrings::RemoteStrings& held) {
    std::vector<std::string> out = raw;
    for (size_t i = out.size(); i-- > 0;) {
        if (i >= tagged.size() || !tagged[i]) continue;
        // NetStringEvent registered the text locally (translateRemoteStringId).
        const uint32_t id = held.hold(raw[i]);
        std::vector<std::string> after(out.begin() + (long)i + 1, out.end());
        out[i] = NetStrings::expand(id, after);
    }
    if (!out.empty() && NetStrings::isTag(out[0])) {
        const size_t space = out[0].find(' ');
        out[0] = space == std::string::npos ? std::string() : out[0].substr(space + 1);
    }
    return out;
}

} // namespace RemoteCommand
