#include "net/remote_command.h"
#include <cassert>

int main() {
    using RemoteCommand::expandTagged;
    // clientCmdChatMessage(%sender, %voice, %pitch, '\c3%1: %2', name, text)
    std::vector<std::string> args{"ChatMessage", "7", "Male1", "1", "%1: %2", "Rigorr", "Escort player %1."};
    expandTagged(args, {true, false, false, false, true, false, false});
    assert(args[4] == "Rigorr: Escort player %1.");
    // A tagged argument expands before the ones in front of it use it.
    std::vector<std::string> nested{"Cmd", "<%1>", "[%1]", "x"};
    expandTagged(nested, {false, true, true, false});
    assert(nested[2] == "[x]" && nested[1] == "<[x]>");
    // Missing arguments vanish; %% and %x keep the second character.
    std::vector<std::string> odd{"%3|%%|%x|%"};
    expandTagged(odd, {true});
    assert(odd[0] == "|%|x|");
    // Arguments that repeat the ones after them stay small.
    std::vector<std::string> bomb(12, "%1%1%1%1%1%1%1%1%1%1%1%1%1%1%1%1");
    bomb.back() = std::string(200, 'x');
    expandTagged(bomb, std::vector<bool>(12, true));
    for (const auto& arg : bomb) assert(arg.size() <= NetStrings::MaxExpandedText);
    assert(bomb[0].size() == NetStrings::MaxExpandedText);
    return 0;
}
