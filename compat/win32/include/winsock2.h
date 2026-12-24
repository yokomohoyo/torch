#pragma once
#include <sys/socket.h>
typedef uintptr_t SOCKET;
#define INVALID_SOCKET (~(SOCKET)0)
#ifndef FD_SETSIZE
#define FD_SETSIZE 64
#endif
typedef struct fd_set { unsigned fd_count; SOCKET fd_array[FD_SETSIZE]; } fd_set;
