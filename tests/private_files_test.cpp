// Private files: modes 0600 and 0700 keep other users out (as access rules on
// Windows), and the login server's keys.json survives being protected.
#include "won/won_crypto.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;

static std::string slurp(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// Nobody but the user (and on Windows the system and administrators) has access.
static bool ownerOnly(const fs::path& path) {
#ifdef _WIN32
    FILE* list = popen(("icacls \"" + path.string() + "\"").c_str(), "r");
    assert(list);
    std::string text;
    for (int c; (c = fgetc(list)) != EOF;) text += (char)c;
    pclose(list);
    int rules = 0;
    for (size_t at = 0; (at = text.find(":(", at)) != std::string::npos; at += 2) ++rules;
    return rules == 3 && text.find("Users:") == std::string::npos && text.find("Everyone:") == std::string::npos;
#else
    struct stat st {};
    assert(stat(path.c_str(), &st) == 0);
    return !(st.st_mode & 077);
#endif
}

int main() {
    // keys.json: created once, read back the same, unreadable to others.
    std::string name = (fs::temp_directory_path() / "torch-private-XXXXXX").string();
    assert(mkdtemp(name.data()));
    const fs::path root = name, state = root / "won", file = state / "keys.json";
    const won::Keys keys = won::provisionKeys(state.string());
    const std::string secret = keys.auth.x.toHex(), stored = slurp(file);
    assert(!secret.empty());
    assert(won::provisionKeys(state.string()).auth.x == keys.auth.x);
    assert(won::loadKeys(file.string())->root.x == keys.root.x);
    assert(slurp(file) == stored);
#ifdef _WIN32
    assert(stored.find(secret) == std::string::npos && stored.find("\"x\"") == std::string::npos);
    // Keys an older version left readable are kept, and encrypted.
    {
        auto key = [](const won::DsaKey& k) {
            return "{\"p\": \"" + k.p.toHex() + "\", \"q\": \"" + k.q.toHex() + "\", \"g\": \"" + k.g.toHex() +
                   "\", \"y\": \"" + k.y.toHex() + "\", \"x\": \"" + k.x.toHex() + "\"}";
        };
        std::ofstream(file, std::ios::binary | std::ios::trunc)
            << "{\"root\": " << key(keys.root) << ", \"auth\": " << key(keys.auth) << "}\n";
        assert(slurp(file).find(secret) != std::string::npos);
        assert(won::provisionKeys(state.string()).auth.x == keys.auth.x);
        assert(slurp(file).find(secret) == std::string::npos);
        assert(won::loadKeys(file.string())->auth.x == keys.auth.x);
    }
    // Keys that cannot be decrypted are reported, never replaced.
    {
        const std::string foreign = "windows-user-encrypted:00112233\n";
        std::ofstream(root / "keys.json", std::ios::binary) << foreign;
        bool refused = false;
        try { won::provisionKeys(root.string()); } catch (const won::WonError&) { refused = true; }
        assert(refused && slurp(root / "keys.json") == foreign);
    }
    std::cout << "key encryption passed\n" << std::flush;
#endif

    // Access rules.
    assert(ownerOnly(root));
    assert(ownerOnly(state));
    assert(ownerOnly(file));
    std::ofstream(root / "plain") << "x";
    const int fd = open((root / "opened").string().c_str(), O_CREAT | O_WRONLY, 0600);
    assert(fd >= 0 && fchmod(fd, 0600) == 0 && write(fd, "x", 1) == 1);
    close(fd);
    assert(ownerOnly(root / "opened") && slurp(root / "opened") == "x");
    assert(chmod((root / "plain").string().c_str(), 0600) == 0);
    assert(ownerOnly(root / "plain") && slurp(root / "plain") == "x");
    // A directory open to others really is reported as such.
    assert(mkdir((root / "won" / "open").string().c_str(), 0755) == 0);
#ifndef _WIN32
    assert(!ownerOnly(root / "won" / "open"));
#endif
    fs::remove_all(root);
    std::cout << "private files test passed\n";
    return 0;
}
