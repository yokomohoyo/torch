// BSD sockets with Winsock's structure layouts and constants.
#pragma once
#include <torch_posix.h>
typedef int socklen_t;
typedef unsigned short sa_family_t;
typedef uint32_t in_addr_t;
typedef uint16_t in_port_t;
struct in_addr { in_addr_t s_addr; };
struct in6_addr { unsigned char s6_addr[16]; };
struct sockaddr { sa_family_t sa_family; char sa_data[14]; };
struct sockaddr_in { sa_family_t sin_family; in_port_t sin_port; struct in_addr sin_addr; char sin_zero[8]; };
struct sockaddr_in6 { sa_family_t sin6_family; in_port_t sin6_port; uint32_t sin6_flowinfo; struct in6_addr sin6_addr; uint32_t sin6_scope_id; };
struct sockaddr_storage { sa_family_t ss_family; char pad1[6]; int64_t align; char pad2[112]; };
struct addrinfo { int ai_flags, ai_family, ai_socktype, ai_protocol; size_t ai_addrlen; char* ai_canonname; struct sockaddr* ai_addr; struct addrinfo* ai_next; };
struct pollfd { int fd; short events, revents; };
typedef unsigned long nfds_t;
#define AF_UNSPEC 0
#define AF_INET 2
#define AF_INET6 23
#define SOCK_STREAM 1
#define SOCK_DGRAM 2
#define SOCK_NONBLOCK 0x10000
#define SOCK_CLOEXEC 0x20000
#define SOL_SOCKET 0xffff
#define SO_REUSEADDR 0x0004
#define SO_KEEPALIVE 0x0008
#define SO_BROADCAST 0x0020
#define SO_SNDBUF 0x1001
#define SO_RCVBUF 0x1002
#define SO_SNDTIMEO 0x1005
#define SO_RCVTIMEO 0x1006
#define SO_ERROR 0x1007
#define SO_TYPE 0x1008
#define IPPROTO_IP 0
#define IPPROTO_TCP 6
#define IPPROTO_UDP 17
#define TCP_NODELAY 1
#define MSG_PEEK 2
#define MSG_NOSIGNAL 0x10000
#define MSG_DONTWAIT 0x20000
#define SHUT_RD 0
#define SHUT_WR 1
#define SHUT_RDWR 2
#define SOMAXCONN 0x7fffffff
#define INADDR_ANY 0u
#define INADDR_LOOPBACK 0x7f000001u
#define INADDR_BROADCAST 0xffffffffu
#define INADDR_NONE 0xffffffffu
#define INET_ADDRSTRLEN 22
#define INET6_ADDRSTRLEN 65
#define AI_PASSIVE 1
#define AI_NUMERICHOST 4
#define AI_NUMERICSERV 8
#define NI_NUMERICHOST 2
#define NI_NUMERICSERV 8
#define POLLIN 0x0001
#define POLLPRI 0x0002
#define POLLOUT 0x0004
#define POLLERR 0x0008
#define POLLHUP 0x0010
#define POLLNVAL 0x0020
extern "C" {
int socket(int family, int type, int protocol) TORCH_SYM(socket);
int bind(int fd, const struct sockaddr* address, socklen_t size) TORCH_SYM(bind);
int connect(int fd, const struct sockaddr* address, socklen_t size) TORCH_SYM(connect);
int listen(int fd, int backlog) TORCH_SYM(listen);
int accept(int fd, struct sockaddr* address, socklen_t* size) TORCH_SYM(accept);
ssize_t send(int fd, const void* data, size_t size, int flags) TORCH_SYM(send);
ssize_t recv(int fd, void* data, size_t size, int flags) TORCH_SYM(recv);
ssize_t sendto(int fd, const void* data, size_t size, int flags, const struct sockaddr* address, socklen_t addressSize) TORCH_SYM(sendto);
ssize_t recvfrom(int fd, void* data, size_t size, int flags, struct sockaddr* address, socklen_t* addressSize) TORCH_SYM(recvfrom);
int getsockname(int fd, struct sockaddr* address, socklen_t* size) TORCH_SYM(getsockname);
int getpeername(int fd, struct sockaddr* address, socklen_t* size) TORCH_SYM(getpeername);
int setsockopt(int fd, int level, int option, const void* value, socklen_t size) TORCH_SYM(setsockopt);
int getsockopt(int fd, int level, int option, void* value, socklen_t* size) TORCH_SYM(getsockopt);
int shutdown(int fd, int how) TORCH_SYM(shutdown);
int getaddrinfo(const char* host, const char* service, const struct addrinfo* hints, struct addrinfo** out) TORCH_SYM(getaddrinfo);
void freeaddrinfo(struct addrinfo* list) TORCH_SYM(freeaddrinfo);
const char* gai_strerror(int code) TORCH_SYM(gai_strerror);
int inet_pton(int family, const char* text, void* out) TORCH_SYM(inet_pton);
const char* inet_ntop(int family, const void* address, char* out, socklen_t size) TORCH_SYM(inet_ntop);
int inet_aton(const char* text, struct in_addr* out) TORCH_SYM(inet_aton);
in_addr_t inet_addr(const char* text) TORCH_SYM(inet_addr);
int poll(struct pollfd* fds, nfds_t count, int timeoutMs) TORCH_SYM(poll);
}
#undef htons
#undef htonl
static inline uint16_t htons(uint16_t v) { return __builtin_bswap16(v); }
static inline uint16_t ntohs(uint16_t v) { return __builtin_bswap16(v); }
static inline uint32_t htonl(uint32_t v) { return __builtin_bswap32(v); }
static inline uint32_t ntohl(uint32_t v) { return __builtin_bswap32(v); }
