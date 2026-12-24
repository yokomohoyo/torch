#pragma once
#include <torch_posix.h>
typedef int posix_spawn_file_actions_t;
typedef int posix_spawnattr_t;
extern "C" {
// File actions are not supported: init reports ENOTSUP so callers fail cleanly.
int posix_spawnp(pid_t* pid, const char* file, const posix_spawn_file_actions_t* actions, const posix_spawnattr_t* attributes, char* const argv[], char* const env[]) TORCH_SYM(posix_spawnp);
}
static inline int posix_spawn_file_actions_init(posix_spawn_file_actions_t*) { return ENOTSUP; }
static inline int posix_spawn_file_actions_destroy(posix_spawn_file_actions_t*) { return 0; }
static inline int posix_spawn_file_actions_adddup2(posix_spawn_file_actions_t*, int, int) { return ENOTSUP; }
static inline int posix_spawn_file_actions_addclosefrom_np(posix_spawn_file_actions_t*, int) { return ENOTSUP; }
