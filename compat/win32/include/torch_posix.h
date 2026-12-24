// Force-included in every C++ file of a Windows build. Declares the POSIX calls
// Torch uses; win32_compat.cpp implements them. Socket descriptors carry the
// SocketTag bit so that close/read/write can tell them from CRT descriptors.
// Never includes windows.h: its macros collide with Torch's own names.
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <direct.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define TORCH_SYM(name) __asm__("torch_posix_" #name)
#ifndef O_CLOEXEC
#define O_CLOEXEC _O_NOINHERIT
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK 0x40000000
#endif
#define F_GETFL 3
#define F_SETFL 4
#define F_DUPFD_CLOEXEC 1030
#define LOCK_EX 2
#define LOCK_NB 4
#define LOCK_UN 8
#define WNOHANG 1
#define WIFEXITED(s) ((s) >= 0)
#define WEXITSTATUS(s) (s)
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#ifndef _SC_PAGESIZE
#define _SC_PAGESIZE 30
#endif
#ifndef SIGPIPE
#define SIGPIPE 13
#endif
#ifndef SIGKILL
#define SIGKILL 9
#endif
#define SA_RESTART 0
#ifndef S_IRWXG
#define S_IRWXG 0
#endif
#ifndef S_IRWXO
#define S_IRWXO 0
#endif

struct sigaction { void (*sa_handler)(int); int sa_mask; int sa_flags; };
#define sigemptyset(set) (*(set) = 0)

extern "C" {
int fcntl(int fd, int command, ...) TORCH_SYM(fcntl);
int flock(int fd, int operation) TORCH_SYM(flock);
int pipe(int fds[2]) TORCH_SYM(pipe);
int pipe2(int fds[2], int flags) TORCH_SYM(pipe2);
int sigaction(int sig, const struct sigaction* action, struct sigaction* previous) TORCH_SYM(sigaction);
pid_t fork(void) TORCH_SYM(fork);
pid_t setsid(void) TORCH_SYM(setsid);
pid_t waitpid(pid_t pid, int* status, int options) TORCH_SYM(waitpid);
int kill(pid_t pid, int sig) TORCH_SYM(kill);
// True for symbolic links and junctions; MinGW's std::filesystem sees neither.
int torch_is_link(const char* path);
// Modes without group and other bits (0600, 0700) become Windows access rules
// for the user alone. Looser modes leave the access rules as they are.
int torch_mkdir(const char* path, int mode);
// Encrypts data for the signed-in Windows user, or decrypts it again. Returns
// a buffer to free(), or null.
char* torch_protect(const char* data, size_t size, int decrypt, size_t* outSize);
ssize_t readlink(const char* path, char* out, size_t size) TORCH_SYM(readlink);
char* realpath(const char* path, char* out) TORCH_SYM(realpath);
int setenv(const char* name, const char* value, int overwrite) TORCH_SYM(setenv);
int unsetenv(const char* name) TORCH_SYM(unsetenv);
int fsync(int fd) TORCH_SYM(fsync);
int fchmod(int fd, int mode) TORCH_SYM(fchmod);
long sysconf(int name) TORCH_SYM(sysconf);
int mprotect(void* address, size_t length, int protection) TORCH_SYM(mprotect);
ssize_t getrandom(void* out, size_t size, unsigned flags) TORCH_SYM(getrandom);
char* mkdtemp(char* path) TORCH_SYM(mkdtemp);
char* strcasestr(const char* text, const char* part) TORCH_SYM(strcasestr);
void* memmem(const void* data, size_t size, const void* part, size_t partSize) TORCH_SYM(memmem);
char* strndup(const char* text, size_t size) TORCH_SYM(strndup);
time_t timegm(struct tm* value) TORCH_SYM(timegm);
}
#ifdef __cplusplus
inline int mkdir(const char* path, int mode) { return torch_mkdir(path, mode); }
#ifndef localtime_r
inline struct tm* torch_localtime_r(const time_t* t, struct tm* out) { return localtime_s(out, t) == 0 ? out : nullptr; }
inline struct tm* torch_gmtime_r(const time_t* t, struct tm* out) { return gmtime_s(out, t) == 0 ? out : nullptr; }
#define localtime_r torch_localtime_r
#define gmtime_r torch_gmtime_r
#endif
#endif
