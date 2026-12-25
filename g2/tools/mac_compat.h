/* mac_compat.h - lets pigeon/src/daemon/g2_live.c build on an arm64 Mac for replays from a file (--file). Force-included by
 * build_live_mac.sh. USB, shared memory and real-time priority are stubs. License: MIT. */
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#define SOCK_CLOEXEC 0
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#define __NR_futex 0
#define syscall(...) (0)

#define sched_setscheduler(p, c, q) ((void)(q), 0)
static inline int accept4(int s, void *a, void *l, int f) { (void)f; return accept(s, (struct sockaddr *)a, (socklen_t *)l); }
#define pthread_setschedparam(t, p, q) ((void)(q), 0)
