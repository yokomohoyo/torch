#pragma once
#include <torch_posix.h>
typedef struct { size_t gl_pathc; char** gl_pathv; size_t gl_offs; } glob_t;
#define GLOB_NOSORT 4
extern "C" {
int glob(const char* pattern, int flags, int (*onError)(const char*, int), glob_t* out) TORCH_SYM(glob);
void globfree(glob_t* list) TORCH_SYM(globfree);
}
