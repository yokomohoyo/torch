#pragma once
#include <filesystem>
#include <system_error>
#ifdef _WIN32
#include <unistd.h>
#endif

// Full path of the running program; empty with `error` set when unknown.
inline std::filesystem::path executablePath(std::error_code& error) {
#ifdef _WIN32
    char buffer[1024];
    const auto n = readlink("/proc/self/exe", buffer, sizeof buffer - 1);  // see compat/win32
    if (n <= 0) { error = std::make_error_code(std::errc::io_error); return {}; }
    buffer[n] = 0;
    error.clear();
    return buffer;
#else
    return std::filesystem::read_symlink("/proc/self/exe", error);
#endif
}
