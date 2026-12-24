#pragma once
#include <torch_posix.h>
#define FNM_PATHNAME 1
#define FNM_NOMATCH 1
extern "C" int fnmatch(const char* pattern, const char* text, int flags) TORCH_SYM(fnmatch);
