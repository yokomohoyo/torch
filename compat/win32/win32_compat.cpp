// Windows implementations of the POSIX calls declared in include/. Compiled
// without that directory on its include path, so it sees the real Winsock.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mstcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <dpapi.h>
#include <aclapi.h>
#include <sddl.h>
#include <errno.h>
#include <fcntl.h>
#include <direct.h>
#include <io.h>
#include <process.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#include <string>
#include <vector>

#define P(name) torch_posix_##name

namespace {
constexpr int SocketTag = 0x40000000;
constexpr int NonBlock = 0x40000000, SockNonBlock = 0x10000, SockCloexec = 0x20000;
constexpr int MsgNoSignal = 0x10000, MsgDontWait = 0x20000;

bool isSocket(int fd) { return fd >= 0 && (fd & SocketTag); }
SOCKET native(int fd) { return isSocket(fd) ? (SOCKET)(fd & ~SocketTag) : INVALID_SOCKET; }
int tagged(SOCKET s) { return (int)s | SocketTag; }

int translate(int error) {
    switch (error) {
    case WSAEWOULDBLOCK: return EAGAIN;
    case WSAEINPROGRESS: return EINPROGRESS;
    case WSAEALREADY: return EALREADY;
    case WSAEINTR: return EINTR;
    case WSAEBADF: case WSAENOTSOCK: return EBADF;
    case WSAEINVAL: return EINVAL;
    case WSAEACCES: return EACCES;
    case WSAEADDRINUSE: return EADDRINUSE;
    case WSAEADDRNOTAVAIL: return EADDRNOTAVAIL;
    case WSAECONNREFUSED: return ECONNREFUSED;
    case WSAECONNRESET: return ECONNRESET;
    case WSAECONNABORTED: return ECONNABORTED;
    case WSAENOTCONN: return ENOTCONN;
    case WSAEISCONN: return EISCONN;
    case WSAETIMEDOUT: return ETIMEDOUT;
    case WSAEHOSTUNREACH: return EHOSTUNREACH;
    case WSAENETUNREACH: return ENETUNREACH;
    case WSAEMSGSIZE: return EMSGSIZE;
    case WSAENOBUFS: return ENOBUFS;
    case WSAEDESTADDRREQ: return EDESTADDRREQ;
    default: return EIO;
    }
}
template <class T> T checked(T result) {
    if (result == (T)SOCKET_ERROR) errno = translate(WSAGetLastError());
    return result;
}
bool wouldBlock(int fd, int flags, short events) {
    if (!(flags & MsgDontWait)) return false;
    WSAPOLLFD p{native(fd), events, 0};
    if (WSAPoll(&p, 1, 0) != 0) return false;
    errno = EAGAIN;
    return true;
}
// Replaces the access rules inherited from the parent folder: this user, the
// system and administrators only. Fails on drives without permissions (exFAT).
int ownerOnly(const char* path) {
    static const std::string user = [] {
        std::string sid;
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return sid;
        alignas(TOKEN_USER) char data[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
        DWORD size = 0;
        char* text = nullptr;
        if (GetTokenInformation(token, TokenUser, data, sizeof data, &size) &&
            ConvertSidToStringSidA(((TOKEN_USER*)data)->User.Sid, &text)) {
            sid = text;
            LocalFree(text);
        }
        CloseHandle(token);
        return sid;
    }();
    const DWORD attributes = GetFileAttributesA(path);
    const std::string inherit = attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) ? "OICI" : "";
    const std::string rules = "D:P(A;" + inherit + ";FA;;;" + user + ")(A;" + inherit + ";FA;;;SY)(A;" + inherit + ";FA;;;BA)";
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    PACL list = nullptr;
    BOOL present = FALSE, defaulted = FALSE;
    const bool ok = !user.empty() &&
        ConvertStringSecurityDescriptorToSecurityDescriptorA(rules.c_str(), SDDL_REVISION_1, &descriptor, nullptr) &&
        GetSecurityDescriptorDacl(descriptor, &present, &list, &defaulted) && present && list &&
        SetNamedSecurityInfoA((char*)path, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                              nullptr, nullptr, list, nullptr) == ERROR_SUCCESS;
    if (descriptor) LocalFree(descriptor);
    if (ok) return 0;
    errno = EPERM;
    return -1;
}
bool isPrivate(int mode) { return !(mode & 077); }
int nativeFlags(int flags) { return flags & ~(MsgNoSignal | MsgDontWait); }

struct Startup {
    Startup() {
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
        // POSIX files have no text mode.
        _fmode = _O_BINARY;
        // Failed asserts go to stderr, not to a message box that blocks a server.
        _set_error_mode(_OUT_TO_STDERR);
        char value[MAX_PATH];
        if (!getenv("HOME") && GetEnvironmentVariableA("USERPROFILE", value, sizeof value)) _putenv_s("HOME", value);
        if (!getenv("TMPDIR") && GetEnvironmentVariableA("TEMP", value, sizeof value)) _putenv_s("TMPDIR", value);
    }
};
// Before other static objects open sockets or files.
Startup startup __attribute__((init_priority(101)));

std::string quoted(const char* argument) {
    std::string out = "\"";
    size_t slashes = 0;
    for (const char* p = argument;; ++p) {
        if (*p == '\\') { ++slashes; continue; }
        if (!*p) { out.append(slashes * 2, '\\'); break; }
        out.append(*p == '"' ? slashes * 2 + 1 : slashes, '\\');
        slashes = 0;
        out += *p;
    }
    return out + '"';
}
}

extern "C" {
int __real_close(int);
int __real_read(int, void*, unsigned);
int __real_write(int, const void*, unsigned);
int __real_open(const char*, int, ...);
int __real_chmod(const char*, int);

ssize_t P(send)(int fd, const void* data, size_t size, int flags) {
    // Winsock takes a buffer of any size whole while the socket has any room, so
    // the caller never sees a slow peer. Pieces make it stop when the socket is
    // full. No datagram is as large as one piece, so none is split.
    constexpr size_t Piece = 64 * 1024;
    size_t sent = 0;
    do {
        const size_t want = size - sent < Piece ? size - sent : Piece;
        const int n = wouldBlock(fd, flags, POLLWRNORM) ? -1
            : checked(send(native(fd), (const char*)data + sent, (int)want, nativeFlags(flags)));
        if (n < 0) return sent ? (ssize_t)sent : -1;
        sent += (size_t)n;
        if ((size_t)n < want) break;
    } while (sent < size);
    return (ssize_t)sent;
}
ssize_t P(recv)(int fd, void* data, size_t size, int flags) {
    if (wouldBlock(fd, flags, POLLRDNORM)) return -1;
    return checked(recv(native(fd), (char*)data, (int)size, nativeFlags(flags)));
}
int __wrap_close(int fd) { return isSocket(fd) ? checked(closesocket(native(fd))) : __real_close(fd); }
int __wrap_read(int fd, void* data, unsigned size) {
    return isSocket(fd) ? (int)P(recv)(fd, data, size, 0) : __real_read(fd, data, size);
}
int __wrap_write(int fd, const void* data, unsigned size) {
    return isSocket(fd) ? (int)P(send)(fd, data, size, 0) : __real_write(fd, data, size);
}
int __wrap_open(const char* path, int flags, ...) {
    va_list args;
    va_start(args, flags);
    const int mode = (flags & _O_CREAT) ? va_arg(args, int) : 0;
    va_end(args);
    if (!strcmp(path, "/dev/null")) path = "NUL";
    // Like POSIX, the mode only counts for a file this call creates.
    const bool restrict = (flags & _O_CREAT) && isPrivate(mode) && GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES;
    const int fd = __real_open(path, (flags & ~NonBlock) | _O_BINARY, mode & (_S_IREAD | _S_IWRITE));
    if (fd >= 0 && restrict) ownerOnly(path);
    return fd;
}
int __wrap_chmod(const char* path, int mode) {
    if (__real_chmod(path, mode & (_S_IREAD | _S_IWRITE)) != 0) return -1;
    return isPrivate(mode) ? ownerOnly(path) : 0;
}
int torch_mkdir(const char* path, int mode) {
    if (_mkdir(path) != 0) return -1;
    if (isPrivate(mode)) ownerOnly(path);
    return 0;
}
// msvcrt's number parsing reads "nan", "inf" and "0x10" as 0; MinGW's own is C99.
double __mingw_strtod(const char*, char**);
float __mingw_strtof(const char*, char**);
double __wrap_strtod(const char* text, char** end) { return __mingw_strtod(text, end); }
float __wrap_strtof(const char* text, char** end) { return __mingw_strtof(text, end); }
double __wrap_atof(const char* text) { return __mingw_strtod(text, nullptr); }
int __wrap_rename(const char* from, const char* to) {
    if (MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING)) return 0;
    errno = GetLastError() == ERROR_FILE_NOT_FOUND ? ENOENT : EACCES;
    return -1;
}

int P(socket)(int family, int type, int protocol) {
    const SOCKET s = WSASocketW(family, type & ~(SockNonBlock | SockCloexec), protocol, nullptr, 0,
                                WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
    if (s == INVALID_SOCKET) { errno = translate(WSAGetLastError()); return -1; }
    if (s >= (SOCKET)SocketTag) { closesocket(s); errno = EMFILE; return -1; }
    if ((type & 0xff) == SOCK_DGRAM) {
        // Otherwise one unreachable peer makes every later recvfrom fail.
        BOOL report = FALSE;
        DWORD returned = 0;
        WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12), &report, sizeof report, nullptr, 0, &returned, nullptr, nullptr);
    }
    if (type & SockNonBlock) { u_long on = 1; ioctlsocket(s, FIONBIO, &on); }
    return tagged(s);
}
int P(bind)(int fd, const sockaddr* a, int n) { return checked(bind(native(fd), a, n)); }
int P(connect)(int fd, const sockaddr* a, int n) {
    const int result = checked(connect(native(fd), a, n));
    if (result < 0 && errno == EAGAIN) errno = EINPROGRESS;
    return result;
}
int P(listen)(int fd, int backlog) { return checked(listen(native(fd), backlog)); }
int P(accept)(int fd, sockaddr* a, int* n) {
    const SOCKET s = accept(native(fd), a, n);
    if (s == INVALID_SOCKET) { errno = translate(WSAGetLastError()); return -1; }
    // Winsock hands down the listener's non-blocking mode; POSIX does not.
    u_long off = 0;
    ioctlsocket(s, FIONBIO, &off);
    return tagged(s);
}
ssize_t P(sendto)(int fd, const void* data, size_t size, int flags, const sockaddr* a, int n) {
    if (wouldBlock(fd, flags, POLLWRNORM)) return -1;
    return checked(sendto(native(fd), (const char*)data, (int)size, nativeFlags(flags), a, n));
}
ssize_t P(recvfrom)(int fd, void* data, size_t size, int flags, sockaddr* a, int* n) {
    if (wouldBlock(fd, flags, POLLRDNORM)) return -1;
    const int got = recvfrom(native(fd), (char*)data, (int)size, nativeFlags(flags), a, n);
    // POSIX truncates an oversized datagram.
    if (got < 0 && WSAGetLastError() == WSAEMSGSIZE) return (ssize_t)size;
    return checked(got);
}
int P(getsockname)(int fd, sockaddr* a, int* n) { return checked(getsockname(native(fd), a, n)); }
int P(getpeername)(int fd, sockaddr* a, int* n) { return checked(getpeername(native(fd), a, n)); }
int P(setsockopt)(int fd, int level, int option, const void* value, int size) {
    // Winsock's SO_REUSEADDR lets two programs share a port; its default
    // already allows the quick rebind POSIX callers want.
    if (level == SOL_SOCKET && option == SO_REUSEADDR) return 0;
    if (level == SOL_SOCKET && (option == SO_RCVTIMEO || option == SO_SNDTIMEO) && size == (int)sizeof(timeval)) {
        const auto* t = (const timeval*)value;
        DWORD ms = (DWORD)(t->tv_sec * 1000 + t->tv_usec / 1000);
        if (!ms && t->tv_usec) ms = 1;
        return checked(setsockopt(native(fd), level, option, (const char*)&ms, sizeof ms));
    }
    return checked(setsockopt(native(fd), level, option, (const char*)value, size));
}
int P(getsockopt)(int fd, int level, int option, void* value, int* size) {
    const int result = checked(getsockopt(native(fd), level, option, (char*)value, size));
    if (!result && level == SOL_SOCKET && option == SO_ERROR && *(int*)value) *(int*)value = translate(*(int*)value);
    return result;
}
int P(shutdown)(int fd, int how) { return checked(shutdown(native(fd), how)); }
int P(getaddrinfo)(const char* h, const char* s, const addrinfo* hints, addrinfo** out) { return getaddrinfo(h, s, hints, out); }
void P(freeaddrinfo)(addrinfo* list) { freeaddrinfo(list); }
const char* P(gai_strerror)(int code) { return gai_strerrorA(code); }
int P(inet_pton)(int f, const char* t, void* o) { return inet_pton(f, t, o); }
const char* P(inet_ntop)(int f, const void* a, char* o, int n) { return inet_ntop(f, a, o, n); }
int P(inet_aton)(const char* t, in_addr* o) { return inet_pton(AF_INET, t, o) == 1; }
unsigned P(inet_addr)(const char* t) { in_addr a; return inet_pton(AF_INET, t, &a) == 1 ? a.s_addr : INADDR_NONE; }

struct PosixPoll { int fd; short events, revents; };
int P(poll)(PosixPoll* fds, unsigned long count, int timeoutMs) {
    std::vector<WSAPOLLFD> list;
    std::vector<unsigned long> index;
    for (unsigned long i = 0; i < count; ++i) {
        fds[i].revents = 0;
        if (!isSocket(fds[i].fd)) continue;
        short events = 0;
        if (fds[i].events & 1) events |= POLLRDNORM;
        if (fds[i].events & 4) events |= POLLWRNORM;
        list.push_back({native(fds[i].fd), events, 0});
        index.push_back(i);
    }
    if (list.empty()) { if (timeoutMs > 0) Sleep(timeoutMs); return 0; }
    int ready = checked(WSAPoll(list.data(), (ULONG)list.size(), timeoutMs));
    for (size_t i = 0; ready > 0 && i < list.size(); ++i) {
        short out = 0;
        if (list[i].revents & POLLRDNORM) out |= 1;
        if (list[i].revents & POLLWRNORM) out |= 4;
        if (list[i].revents & POLLERR) out |= 8;
        if (list[i].revents & POLLHUP) out |= 0x10;
        if (list[i].revents & POLLNVAL) out |= 0x20;
        fds[index[i]].revents = out;
    }
    return ready;
}

int P(fcntl)(int fd, int command, ...) {
    va_list args;
    va_start(args, command);
    const int value = va_arg(args, int);
    va_end(args);
    if (!isSocket(fd)) { errno = EINVAL; return -1; }
    if (command == 3) return 0;
    if (command != 4) { errno = EINVAL; return -1; }
    u_long on = (value & NonBlock) != 0;
    return checked(ioctlsocket(native(fd), FIONBIO, &on));
}
// A loopback pair, so the ends work with poll like a POSIX pipe's.
int P(pipe2)(int fds[2], int flags) {
    const SOCKET listener = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int size = sizeof address;
    SOCKET writer = INVALID_SOCKET, reader = INVALID_SOCKET;
    if (listener != INVALID_SOCKET && !bind(listener, (sockaddr*)&address, size) && !listen(listener, 1) &&
        !getsockname(listener, (sockaddr*)&address, &size)) {
        writer = socket(AF_INET, SOCK_STREAM, 0);
        if (writer != INVALID_SOCKET && !connect(writer, (sockaddr*)&address, size)) {
            sockaddr_in local{}, peer{};
            int n = sizeof local, m = sizeof peer;
            reader = accept(listener, (sockaddr*)&peer, &m);
            // Another local program could have connected first.
            if (reader != INVALID_SOCKET &&
                (getsockname(writer, (sockaddr*)&local, &n) || local.sin_port != peer.sin_port)) {
                closesocket(reader);
                reader = INVALID_SOCKET;
            }
        }
    }
    if (listener != INVALID_SOCKET) closesocket(listener);
    if (reader == INVALID_SOCKET) {
        if (writer != INVALID_SOCKET) closesocket(writer);
        errno = EMFILE;
        return -1;
    }
    BOOL noDelay = TRUE;
    setsockopt(writer, IPPROTO_TCP, TCP_NODELAY, (const char*)&noDelay, sizeof noDelay);
    u_long on = (flags & NonBlock) != 0;
    ioctlsocket(reader, FIONBIO, &on);
    ioctlsocket(writer, FIONBIO, &on);
    fds[0] = tagged(reader);
    fds[1] = tagged(writer);
    return 0;
}
int P(pipe)(int fds[2]) { return P(pipe2)(fds, 0); }

int P(flock)(int fd, int operation) {
    const HANDLE file = (HANDLE)_get_osfhandle(fd);
    OVERLAPPED at{};
    const BOOL ok = (operation & 8) ? UnlockFileEx(file, 0, 1, 0, &at)
        : LockFileEx(file, LOCKFILE_EXCLUSIVE_LOCK | ((operation & 4) ? LOCKFILE_FAIL_IMMEDIATELY : 0), 0, 1, 0, &at);
    if (ok) return 0;
    errno = EAGAIN;
    return -1;
}
struct PosixSigaction { void (*handler)(int); int mask, flags; };
int P(sigaction)(int sig, const PosixSigaction* action, PosixSigaction* previous) {
    if (sig == 13) { if (previous) *previous = {}; return 0; }  // no SIGPIPE on Windows
    void (*old)(int) = action ? signal(sig, action->handler) : SIG_DFL;
    if (previous) *previous = {old, 0, 0};
    return old == SIG_ERR ? -1 : 0;
}
pid_t P(fork)(void) { errno = ENOSYS; return -1; }
pid_t P(setsid)(void) { errno = ENOSYS; return -1; }
int P(posix_spawnp)(pid_t* pid, const char* file, const int* actions, const int*, char* const argv[], char* const[]) {
    if (actions) return ENOTSUP;
    std::string line;
    for (int i = 0; argv[i]; ++i) line += (i ? " " : "") + quoted(i ? argv[i] : file);
    STARTUPINFOA info{};
    info.cb = sizeof info;
    PROCESS_INFORMATION process{};
    if (!CreateProcessA(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &info, &process))
        return ENOENT;
    CloseHandle(process.hThread);
    *pid = (pid_t)(intptr_t)process.hProcess;  // the handle stands in for the pid until waitpid
    return 0;
}
pid_t P(waitpid)(pid_t pid, int* status, int options) {
    const HANDLE process = (HANDLE)(intptr_t)pid;
    const DWORD waited = WaitForSingleObject(process, (options & 1) ? 0 : INFINITE);
    if (waited == WAIT_TIMEOUT) return 0;
    if (waited != WAIT_OBJECT_0) { errno = ECHILD; return -1; }
    DWORD code = 1;
    GetExitCodeProcess(process, &code);
    CloseHandle(process);
    if (status) *status = (int)(code & 0x7fffffff);
    return pid;
}
int P(kill)(pid_t, int) { errno = ENOSYS; return -1; }
char* torch_protect(const char* data, size_t size, int decrypt, size_t* outSize) {
    DATA_BLOB in{(DWORD)size, (BYTE*)data}, out{};
    const BOOL ok = decrypt
        ? CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)
        : CryptProtectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
    if (!ok) return nullptr;
    char* copy = (char*)malloc(out.cbData ? out.cbData : 1);
    if (copy) { memcpy(copy, out.pbData, out.cbData); *outSize = out.cbData; }
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return copy;
}
int torch_is_link(const char* path) {
    WIN32_FIND_DATAA found;
    const HANDLE search = FindFirstFileA(path, &found);
    if (search == INVALID_HANDLE_VALUE) return 0;
    FindClose(search);
    // Only real links: cloud-synced files are reparse points too.
    return (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
           (found.dwReserved0 == IO_REPARSE_TAG_SYMLINK || found.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT);
}
ssize_t P(readlink)(const char* path, char* out, size_t size) {
    if (strcmp(path, "/proc/self/exe")) { errno = EINVAL; return -1; }
    const DWORD n = GetModuleFileNameA(nullptr, out, (DWORD)size);
    if (!n || n >= size) { errno = EIO; return -1; }
    for (DWORD i = 0; i < n; ++i) if (out[i] == '\\') out[i] = '/';
    return n;
}
char* P(realpath)(const char* path, char* out) {
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) { errno = ENOENT; return nullptr; }
    char* full = _fullpath(out, path, MAX_PATH);
    for (char* p = full; p && *p; ++p) if (*p == '\\') *p = '/';
    return full;
}
int P(setenv)(const char* name, const char* value, int overwrite) {
    return !overwrite && getenv(name) ? 0 : _putenv_s(name, value) ? -1 : 0;
}
int P(unsetenv)(const char* name) { return _putenv_s(name, "") ? -1 : 0; }
int P(fsync)(int fd) { return _commit(fd); }
int P(fchmod)(int fd, int mode) {
    if (!isPrivate(mode)) return 0;
    char path[1024];
    const DWORD n = GetFinalPathNameByHandleA((HANDLE)_get_osfhandle(fd), path, sizeof path, FILE_NAME_NORMALIZED);
    if (!n || n >= sizeof path) { errno = EBADF; return -1; }
    return ownerOnly(path);
}
long P(sysconf)(int) { SYSTEM_INFO info; GetSystemInfo(&info); return (long)info.dwPageSize; }
int P(mprotect)(void*, size_t, int) { errno = ENOSYS; return -1; }
ssize_t P(getrandom)(void* out, size_t size, unsigned) {
    if (BCryptGenRandom(nullptr, (PUCHAR)out, (ULONG)size, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0) return (ssize_t)size;
    errno = EIO;
    return -1;
}
char* P(mkdtemp)(char* path) {
    const size_t n = strlen(path);
    if (n < 6) { errno = EINVAL; return nullptr; }
    for (int attempt = 0; attempt < 100; ++attempt) {
        unsigned char random[6];
        if (P(getrandom)(random, sizeof random, 0) < 0) return nullptr;
        for (int i = 0; i < 6; ++i) path[n - 6 + i] = "abcdefghijklmnopqrstuvwxyz012345"[random[i] & 31];
        if (CreateDirectoryA(path, nullptr)) { ownerOnly(path); return path; }
        if (GetLastError() != ERROR_ALREADY_EXISTS) break;
    }
    errno = EACCES;
    return nullptr;
}
char* P(strcasestr)(const char* text, const char* part) {
    const size_t n = strlen(part);
    for (;; ++text) {
        if (!_strnicmp(text, part, n)) return (char*)text;
        if (!*text) return nullptr;
    }
}
void* P(memmem)(const void* data, size_t size, const void* part, size_t partSize) {
    const char* p = (const char*)data;
    for (size_t i = 0; i + partSize <= size; ++i) if (!memcmp(p + i, part, partSize)) return (void*)(p + i);
    return nullptr;
}
char* P(strndup)(const char* text, size_t size) {
    const size_t n = strnlen(text, size);
    char* out = (char*)malloc(n + 1);
    if (out) { memcpy(out, text, n); out[n] = 0; }
    return out;
}
time_t P(timegm)(tm* value) { return _mkgmtime(value); }

int P(fnmatch)(const char* p, const char* s, int flags) {
    const bool pathname = flags & 1;  // wildcards do not match '/'
    for (; *p; ++p) {
        if (*p == '*') {
            while (*p == '*') ++p;
            for (;; ++s) {
                if (P(fnmatch)(p, s, flags) == 0) return 0;
                if (!*s || (pathname && *s == '/')) return 1;
            }
        }
        if (!*s) return 1;
        if (*p == '?') {
            if (pathname && *s == '/') return 1;
        } else if (*p == '[' && strchr(p + 2, ']')) {
            if (pathname && *s == '/') return 1;
            const bool negate = p[1] == '!' || p[1] == '^';
            p += negate ? 2 : 1;
            bool match = false;
            const char* first = p;
            for (; *p && (*p != ']' || p == first); ++p) {
                if (p[1] == '-' && p[2] && p[2] != ']') {
                    match |= (unsigned char)*s >= (unsigned char)*p && (unsigned char)*s <= (unsigned char)p[2];
                    p += 2;
                } else match |= *s == *p;
            }
            if (!*p || match == negate) return 1;
        } else {
            if (*p == '\\' && p[1]) ++p;
            if (*p != *s) return 1;
        }
        ++s;
    }
    return *s ? 1 : 0;
}

struct PosixGlob { size_t count; char** paths; size_t offset; };
int P(glob)(const char* pattern, int, int (*)(const char*, int), PosixGlob* out) {
    *out = {};
    WIN32_FIND_DATAA found;
    const HANDLE search = FindFirstFileA(pattern, &found);
    if (search == INVALID_HANDLE_VALUE) return 3;
    std::string directory = pattern;
    const size_t slash = directory.find_last_of("/\\");
    directory.resize(slash == std::string::npos ? 0 : slash + 1);
    do {
        if (found.cFileName[0] == '.') continue;
        out->paths = (char**)realloc(out->paths, (out->count + 1) * sizeof(char*));
        out->paths[out->count++] = _strdup((directory + found.cFileName).c_str());
    } while (FindNextFileA(search, &found));
    FindClose(search);
    return out->count ? 0 : 3;
}
void P(globfree)(PosixGlob* list) {
    for (size_t i = 0; i < list->count; ++i) free(list->paths[i]);
    free(list->paths);
    *list = {};
}
}
