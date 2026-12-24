#include "fs/path_policy.h"
#include <mutex>
#include <unordered_map>
#include <filesystem>
#include <string>

namespace TorchPath {

#ifdef _WIN32
// Canonicalising queries every component, which on Windows costs more than
// reading most assets, and MinGW's version does not follow links. Tidy the
// path as text instead, and let linkBelowRoot refuse links.
static std::filesystem::path canonicalPath(const char* name, std::error_code& error) {
    const auto path = std::filesystem::absolute(name, error).lexically_normal();
    return path.has_filename() ? path : path.parent_path();
}

// A link anywhere below the root could lead out of it. Directories are looked
// up once; the last component is checked on every call.
static bool linkBelowRoot(const std::filesystem::path& root, const std::filesystem::path& relative) {
    static std::mutex mutex;
    static std::unordered_map<std::string, bool> directories;
    std::filesystem::path current = root;
    for (auto it = relative.begin(); it != relative.end();) {
        current /= *it;
        const std::string name = current.string();
        if (++it == relative.end()) return torch_is_link(name.c_str());
        std::lock_guard<std::mutex> lock(mutex);
        const auto [entry, added] = directories.try_emplace(name, false);
        if (added) entry->second = torch_is_link(name.c_str());
        if (entry->second) return true;
    }
    return false;
}
#else
static std::filesystem::path canonicalPath(const char* name, std::error_code& error) {
    return std::filesystem::weakly_canonical(name, error);
}
#endif

bool staysWithinRoot(const char* root, const char* candidate) {
    if (!root || !candidate) return false;
    std::error_code error;
    const std::filesystem::path canonicalRoot = canonicalPath(root, error);
    if (error) return false;
    error.clear();
    const std::filesystem::path canonicalCandidate = canonicalPath(candidate, error);
    if (error) return false;
    const std::filesystem::path relative =
        canonicalCandidate.lexically_relative(canonicalRoot);
    if (relative.empty() || relative == ".") return false;
    const auto first = relative.begin();
    if (first == relative.end() || first->string() == "..") return false;
#ifdef _WIN32
    if (linkBelowRoot(canonicalRoot, relative)) return false;
#endif
    return true;
}

bool isSafeLogicalPath(const char* path) {
    if (!path || !path[0]) return false;
    const std::string value(path);
    if (value.find('\0') != std::string::npos || value.find('\\') != std::string::npos)
        return false;
    const std::filesystem::path logical(value);
    if (logical.is_absolute() || logical.has_root_name() || logical.has_root_directory())
        return false;
    for (const auto& component : logical) {
        if (component == ".." || component == ".") return false;
    }
    return true;
}

bool safeOutputPath(const char* root, const char* logicalName, std::string& result) {
    if (!root || !logicalName || !isSafeLogicalPath(logicalName)) return false;
    std::error_code error;
    if (!std::filesystem::is_directory(root, error)) return false;
    error.clear();
    const std::filesystem::path rootPath = std::filesystem::weakly_canonical(root, error);
    if (error) return false;
    const std::filesystem::path candidate = rootPath / logicalName;
    if (!staysWithinRoot(rootPath.generic_string().c_str(), candidate.generic_string().c_str())) return false;
    result = candidate.generic_string();
    return true;
}

}
