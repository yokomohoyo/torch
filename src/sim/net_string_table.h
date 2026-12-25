#pragma once
// sim/netStringTable.cc: tagged strings. A tag is StringTagPrefixByte (1)
// followed by the decimal id; ids are 1..1023, reference counted and shared
// by text.
#include <cstdint>
#include <cstdlib>
#include <list>
#include <string>
#include <unordered_map>
#include <vector>

namespace NetStrings {

constexpr char TagPrefix = '\x01';
constexpr uint32_t MaxStrings = 1024;

// NetStringTable::addString: one more reference to `text` (id 0 when full).
uint32_t add(const std::string& text);
void remove(uint32_t id);
// The text of a live id, or nullptr.
const std::string* lookup(uint32_t id);
// OP_TAG_TO_STR: a 'literal' converts once; evaluating it again does not
// take another reference.
std::string literal(const std::string& text);

// The references the texts of one remote side hold. Only the most recent
// ones are kept, so what a peer sends cannot use up the table.
class RemoteStrings {
public:
    explicit RemoteStrings(size_t limit) : limit_(limit) {}
    ~RemoteStrings() { trim(0); }
    RemoteStrings(const RemoteStrings&) = delete;
    RemoteStrings& operator=(const RemoteStrings&) = delete;
    // The id of `text`, referenced at least until the next trim().
    uint32_t hold(const std::string& text);
    void trim() { trim(limit_); }
    void trim(size_t count);

private:
    struct Held { std::string text; uint32_t id; };
    size_t limit_;
    std::list<Held> recent_; // latest first
    std::unordered_map<std::string, std::list<Held>::iterator> byText_;
};

inline bool isTag(const std::string& value) { return !value.empty() && value[0] == TagPrefix; }
inline uint32_t tagId(const std::string& value) {
    return (uint32_t)std::strtoul(value.c_str() + (isTag(value) ? 1 : 0), nullptr, 10);
}
inline std::string tag(uint32_t id) { return std::string(1, TagPrefix) + std::to_string(id); }

// NetStringTable::expandString: "\x01<id> " then the text with %1-%9
// replaced by args (tags in args contribute their text after the space).
// Expanded text is cut at MaxExpandedText: every argument can repeat the ones
// after it, so a small packet could otherwise grow to gigabytes.
constexpr size_t MaxExpandedText = 4096;
std::string expand(uint32_t id, const std::vector<std::string>& args);

} // namespace NetStrings
