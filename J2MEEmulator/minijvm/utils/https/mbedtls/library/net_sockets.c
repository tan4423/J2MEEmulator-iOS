/*
 *  TCP/IP or UDP/IP networking functions
 *
 *  Copyright (C) 2006-2015, ARM Limited, All Rights Reserved
 *  SPDX-License-Identifier: Apache-2.0
 *
 *  Licensed under the Apache License, Version 2.0 (the "License"); you may
 *  not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 *  WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 *
 *  This file is part of mbed TLS (https://tls.mbed.org)
 */

#if !defined(MBEDTLS_CONFIG_FILE)
#include "mbedtls/config.h"
#else
#include MBEDTLS_CONFIG_FILE
#endif

#if defined(MBEDTLS_NET_C)

#if !defined(unix) && !defined(__unix__) && !defined(__unix) && \
    !defined(__APPLE__) && !defined(_WIN32)
#error "This module only works on Unix and Windows, see MBEDTLS_NET_C in config.h"
#endif

#if defined(MBEDTLS_PLATFORM_C)
#include "mbedtls/platform.h"
#else
#include <stdlib.h>
#endif

#include "mbedtls/net_sockets.h"

#include <string.h>

#if (defined(_WIN32) || defined(_WIN32_WCE)) && !defined(EFIX64) && \
    !defined(EFI32)

#ifdef _WIN32_WINNT
#undef _WIN32_WINNT
#endif
/* Enables getaddrinfo() & Co */
#define _WIN32_WINNT 0x0501
#include <ws2tcpip.h>

#include <winsock2.h>
#include <windows.h>

#if defined(_MSC_VER)
#if defined(_WIN32_WCE)
#pragma comment( lib, "ws2.lib" )
#else
#pragma comment( lib, "ws2_32.lib" )
#endif
#endif /* _MSC_VER */

#define read(fd,buf,len)        recv(fd,(char*)buf,(int) len,0)
#define write(fd,buf,len)       send(fd,(char*)buf,(int) len,0)
#define close(fd)               closesocket(fd)

static int wsa_init_done = 0;

#else /* ( _WIN32 || _WIN32_WCE ) && !EFIX64 && !EFI32 */

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/time.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <netdb.h>
#include <errno.h>
#if defined(__APPLE__) || defined(__linux__)
#include <poll.h>
#include <limits.h>
#endif

#endif /* ( _WIN32 || _WIN32_WCE ) && !EFIX64 && !EFI32 */

/* Some MS functions want int and MSVC warns if we pass size_t,
 * but the standard fucntions use socklen_t, so cast only for MSVC */
#if defined(_MSC_VER)
#define MSVC_INT_CAST   (int)
#else
#define MSVC_INT_CAST
#endif

#include <stdio.h>

#include <time.h>

#include <stdint.h>
#include "../../../../jvm/jarbox_net_lifecycle.h"
#include "../../../../jvm/jarbox_apple_send.h"

/* JARBOX_NET_LIFECYCLE_BEGIN: production POSIX registry; fixture compiles this block. */
#if defined(__APPLE__) || defined(__linux__)
#include <pthread.h>
#include <stdlib.h>
#include <time.h>
#if defined(__APPLE__)
#include <netinet/tcp.h>
#include <stddef.h>
#endif
typedef struct JarBoxNetFd {
    struct JarBoxNetFd *next, *hash_next;
    JarBoxSession *owner;
    int fd;
    _Alignas(8) uint64_t lease_state;
#if defined(__APPLE__)
    unsigned ping_candidate;
    uint64_t ping_rxpackets, ping_last_poll_ms, ping_last_progress_ms;
#endif
} JarBoxNetFd;
#define JBN_CLOSING (UINT64_C(1)<<32)
#define JBN_COUNT_MASK (JBN_CLOSING-1)
static inline uint64_t jbn_state(JarBoxNetFd *p) {
    return __atomic_load_n(&p->lease_state,__ATOMIC_ACQUIRE);
}
static inline int jbn_closing(JarBoxNetFd *p) {
    return (jbn_state(p)&JBN_CLOSING)!=0;
}
static inline unsigned jbn_close(JarBoxNetFd *p) {
    return (unsigned)(__atomic_fetch_or(&p->lease_state,JBN_CLOSING,__ATOMIC_ACQ_REL)&JBN_COUNT_MASK);
}
static JarBoxNetFd *jarbox_net_fds;
#define JBN_FD_BUCKETS 256u
static JarBoxNetFd *jarbox_net_index[JBN_FD_BUCKETS];
/* Caller holds registry mutex. Owner drain still uses the full list. */
static unsigned jarbox_net_bucket(int fd) {return (unsigned)fd & (JBN_FD_BUCKETS-1u);}
static JarBoxNetFd *jarbox_net_find(int fd) {
    JarBoxNetFd *p=jarbox_net_index[jarbox_net_bucket(fd)];
    while(p && p->fd!=fd)p=p->hash_next;
    return p;
}
static void jarbox_net_index_remove(JarBoxNetFd *entry) {
    JarBoxNetFd **p=&jarbox_net_index[jarbox_net_bucket(entry->fd)];
    while(*p && *p!=entry)p=&(*p)->hash_next;
    if(*p)*p=entry->hash_next;
}
static pthread_mutex_t jarbox_net_lock = PTHREAD_MUTEX_INITIALIZER;
static _Thread_local JarBoxNetScope jarbox_net_scope;
typedef struct {
    JarBoxSession *owner;
    int connect_ms, read_ms, failure;
} JarBoxHttpScope;
static _Thread_local JarBoxHttpScope jarbox_http_scopes[8];
static _Thread_local unsigned jarbox_http_depth;
static JarBoxHttpScope *jarbox_http_current(void) {
    return jarbox_http_depth ? &jarbox_http_scopes[jarbox_http_depth - 1] : NULL;
}
int jarbox_net_http_begin(JarBoxSession *owner, int connect_ms, int read_ms) {
    if (!owner || connect_ms < 0 || read_ms < 0 || jarbox_http_depth >= 8) return -1;
    jarbox_http_scopes[jarbox_http_depth++] = (JarBoxHttpScope){owner, connect_ms, read_ms, 0};
    return 0;
}
int jarbox_net_http_end(JarBoxSession *owner) {
    JarBoxHttpScope *s = jarbox_http_current();
    if (!s || s->owner != owner) return 0;
    int result = s->failure;
    *s = (JarBoxHttpScope){0};
    --jarbox_http_depth;
    return result;
}
int jarbox_net_http_status(void) {
    JarBoxHttpScope *s = jarbox_http_current();
    return s ? s->failure : 0;
}
int jarbox_net_http_read_ms(void) {
    JarBoxHttpScope *s = jarbox_http_current();
    if (!s) return 0;
    int limit = s->read_ms;
    // During TLS handshake, also honor the connect wait limit.
    if (jarbox_net_scope.owner == s->owner && jarbox_net_scope.timeout_ms > 0 &&
        (!limit || jarbox_net_scope.timeout_ms < limit))
        limit = jarbox_net_scope.timeout_ms;
    return limit;
}
int jarbox_net_http_fail(int kind, int *fd) {
    JarBoxHttpScope *s = jarbox_http_current();
    if (!s) return 0;
    if (!s->failure) s->failure = kind;
    // Do not reuse a connection with a truncated response. Verify its
    // registry owner while holding the same lock as descriptor close.
    if (fd) {
        pthread_mutex_lock(&jarbox_net_lock);
        JarBoxNetFd *p=jarbox_net_find(*fd);
        if(p && p->owner==s->owner)shutdown(p->fd,SHUT_RDWR);
        pthread_mutex_unlock(&jarbox_net_lock);
    }
    return 1;
}
JarBoxNetScope jarbox_net_scope_enter(JarBoxSession *owner, int timeout_ms) {
    JarBoxNetScope prior = jarbox_net_scope;
    jarbox_net_scope.owner = owner;
    jarbox_net_scope.opening_fd = NULL;
    JarBoxHttpScope *s = jarbox_http_current();
    jarbox_net_scope.timeout_ms = timeout_ms > 0 ? timeout_ms :
        s && s->owner == owner ? s->connect_ms : 0;
    return prior;
}
void jarbox_net_scope_leave(JarBoxNetScope prior) { jarbox_net_scope = prior; }
static int jarbox_net_owner_stopped(JarBoxSession *owner) {
    return owner && (__atomic_load_n(&owner->network_stopping, __ATOMIC_ACQUIRE) ||
                     jarbox_session_phase(owner) >= JARBOX_SESSION_STOPPING);
}
/* -1 fresh/retryable, -2 opening, -3 explicitly closed. Java handles
 * never expose a candidate fd until the whole connect/bind has succeeded. */
int jarbox_net_open_begin(int *fd) {
    pthread_mutex_lock(&jarbox_net_lock);
    int ok=fd && *fd==-1;
    if(ok)*fd=-2;
    pthread_mutex_unlock(&jarbox_net_lock);
    return ok;
}
void jarbox_net_scope_opening(int *fd) {jarbox_net_scope.opening_fd=fd;}
static int jarbox_net_open_cancelled(void) {
    int *fd=jarbox_net_scope.opening_fd;
    if(!fd)return 0;
    pthread_mutex_lock(&jarbox_net_lock);
    int cancelled=*fd!=-2;
    pthread_mutex_unlock(&jarbox_net_lock);
    return cancelled;
}
int jarbox_net_open_finish(JarBoxSession *owner,int *fd,int *candidate,int success) {
    pthread_mutex_lock(&jarbox_net_lock);
    int ok=0;
    if(fd && *fd==-2) {
        JarBoxNetFd *entry=candidate && *candidate>=0 ? jarbox_net_find(*candidate):NULL;
        if(success && candidate && *candidate>=0 && !jarbox_net_owner_stopped(owner) &&
           ((entry && entry->owner==owner && !jbn_closing(entry)) || (!entry && !owner))) {
            *fd=*candidate;*candidate=-1;ok=1;
        } else *fd=-1;
    }
    pthread_mutex_unlock(&jarbox_net_lock);
    return ok;
}
static int jarbox_net_register(int fd) {
    if (fd < 0 || !jarbox_net_scope.owner) return fd;
#if defined(__APPLE__)
    if(jarbox_apple_prepare_send(fd)!=0) {
        int saved=errno;
        close(fd);
        errno=saved;
        return -1;
    }
#endif
    JarBoxNetFd *entry = malloc(sizeof(*entry));
    pthread_mutex_lock(&jarbox_net_lock);
    if (!entry || jarbox_net_owner_stopped(jarbox_net_scope.owner)) {
        pthread_mutex_unlock(&jarbox_net_lock);
        free(entry);
        close(fd);
        errno = ECANCELED;
        return -1;
    }
    entry->owner = jarbox_net_scope.owner;
    entry->fd = fd;
    entry->lease_state=0;
#if defined(__APPLE__)
    entry->ping_candidate=0;entry->ping_rxpackets=entry->ping_last_poll_ms=entry->ping_last_progress_ms=0;
#endif
    entry->next = jarbox_net_fds;
    jarbox_net_fds = entry;
    unsigned bucket=jarbox_net_bucket(fd);
    entry->hash_next=jarbox_net_index[bucket];
    jarbox_net_index[bucket]=entry;
    pthread_mutex_unlock(&jarbox_net_lock);
    return fd;
}
static int jarbox_net_socket(int family, int type, int protocol) {
    if (jarbox_net_owner_stopped(jarbox_net_scope.owner) || jarbox_net_open_cancelled() || jarbox_net_http_status()) {
        errno = ECANCELED;
        return -1;
    }
    return jarbox_net_register((int)socket(family, type, protocol));
}
int jarbox_net_acquire(JarBoxSession *owner,int *fd,JarBoxNetLease *lease) {
    *lease=(JarBoxNetLease){-1,NULL};
    if(!fd)return 0;
    pthread_mutex_lock(&jarbox_net_lock);
    int value=*fd;
    if(value>=0 && !jarbox_net_owner_stopped(owner)) {
        JarBoxNetFd *p=jarbox_net_find(value);
        if(p && p->owner==owner && !jbn_closing(p) && (jbn_state(p)&JBN_COUNT_MASK)<UINT_MAX) {
            __atomic_fetch_add(&p->lease_state,1,__ATOMIC_ACQ_REL);lease->fd=value;lease->entry=p;
        } else if(!p && !owner) {
            // Non-VM callers retain the historical unmanaged contract.
            lease->fd=value;
        }
    }
    pthread_mutex_unlock(&jarbox_net_lock);
    return lease->fd>=0;
}
/* Mark only an outbound TCP Java connection, not an HTTP scoped request,
 * listener, UDP or TLS duplicate. Called once on successful connect. */
void jarbox_net_ping_mark(JarBoxSession *owner, const JarBoxNetLease *lease) {
#if defined(__APPLE__)
    if(!owner||!lease||!lease->entry||jarbox_http_current())return;
    pthread_mutex_lock(&jarbox_net_lock);
    JarBoxNetFd *p=lease->entry;
    if(p->owner==owner&&!jbn_closing(p))p->ping_candidate=1;
    pthread_mutex_unlock(&jarbox_net_lock);
#else
    (void)owner;(void)lease;
#endif
}
/* Only the visible frame consumer calls this, at most once per second.
 * No network operation, no extra descriptor, no wait for registry lock.
 * Receive packet progress is a liveness proxy, not an RTT-sample timestamp. */
int jarbox_net_ping_ms(JarBoxSession *owner,int reset) {
#if defined(__APPLE__) && defined(TCP_CONNECTION_INFO)
    if(!owner||jarbox_net_owner_stopped(owner)||pthread_mutex_trylock(&jarbox_net_lock))return -1;
    int result=-1;
    JarBoxNetFd *chosen=NULL;
    if(jarbox_net_owner_stopped(owner))goto done;
    for(JarBoxNetFd *p=jarbox_net_fds;p;p=p->next){
        if(p->owner!=owner||jbn_closing(p)||!p->ping_candidate)continue;
        if(chosen)goto done; /* ambiguous: never pick the fastest socket */
        chosen=p;
    }
    if(!chosen)goto done;
    struct tcp_connection_info info={0};
    socklen_t size=sizeof(info);
    struct timespec now;
    if(clock_gettime(CLOCK_MONOTONIC,&now)!=0)goto done;
    uint64_t ms=(uint64_t)now.tv_sec*1000u+(uint64_t)now.tv_nsec/1000000u;
    if(getsockopt(chosen->fd,IPPROTO_TCP,TCP_CONNECTION_INFO,&info,&size)!=0||
       size<offsetof(struct tcp_connection_info,tcpi_rxpackets)+sizeof(info.tcpi_rxpackets)||
       info.tcpi_state!=4||!info.tcpi_srtt){ /* Darwin TCPS_ESTABLISHED */
        chosen->ping_last_poll_ms=chosen->ping_last_progress_ms=0;
        goto done;
    }
    if(reset||!chosen->ping_last_poll_ms||ms<chosen->ping_last_poll_ms||ms-chosen->ping_last_poll_ms>2500){
        chosen->ping_last_progress_ms=0;
    }else if(info.tcpi_rxpackets!=chosen->ping_rxpackets){
        chosen->ping_last_progress_ms=ms;
    }
    chosen->ping_rxpackets=info.tcpi_rxpackets;
    chosen->ping_last_poll_ms=ms;
    if(chosen->ping_last_progress_ms&&ms-chosen->ping_last_progress_ms<=5000&&info.tcpi_srtt<=INT_MAX)
        result=(int)info.tcpi_srtt; /* Darwin already reports ms */
done:
    pthread_mutex_unlock(&jarbox_net_lock);
    return result;
#else
    (void)owner;(void)reset;return -1;
#endif
}
void jarbox_net_release(JarBoxNetLease *lease) {
    JarBoxNetFd *entry=lease->entry;
    *lease=(JarBoxNetLease){-1,NULL};
    if(!entry)return;
    /* An open-state CAS consumes our lease; after success do not touch entry.
     * Once closing is visible, release under registry lock, retaining the
     * lease until that lock is acquired. Only that slow path may free it. */
    uint64_t state=jbn_state(entry);
    while (!(state&JBN_CLOSING)) {
        if (__atomic_compare_exchange_n(&entry->lease_state,&state,state-1,0,
                                        __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) return;
    }
    int fd=-1;
    pthread_mutex_lock(&jarbox_net_lock);
    if ((__atomic_fetch_sub(&entry->lease_state,1,__ATOMIC_ACQ_REL)&JBN_COUNT_MASK)==1) {
        JarBoxNetFd **p=&jarbox_net_fds;
        while(*p && *p!=entry)p=&(*p)->next;
        if(*p) {
            *p=entry->next;fd=entry->fd;jarbox_net_index_remove(entry);free(entry);
        }
    }
    pthread_mutex_unlock(&jarbox_net_lock);
    if(fd>=0)close(fd);
}
static void jarbox_net_close_value(int *value, int shutdown_first, int replacement) {
    pthread_mutex_lock(&jarbox_net_lock);
    int fd = *value;
    *value = replacement;
    if (fd >= 0) {
        JarBoxNetFd **p = &jarbox_net_fds;
        while (*p && (*p)->fd != fd) p = &(*p)->next;
        if (*p) {
            JarBoxNetFd *entry = *p;
            if(jbn_close(entry)) {
                // Wake the outstanding syscall before deferring close.
                shutdown(fd,SHUT_RDWR);
                fd=-1;
            } else {
                *p = entry->next;
                jarbox_net_index_remove(entry);
                free(entry);
            }
        }
        if (shutdown_first && fd>=0) shutdown(fd, SHUT_RDWR);
    }
    pthread_mutex_unlock(&jarbox_net_lock);
    // SO_LINGER can make close slow. Never hold the global registry lock
    // across close; the fd remains allocated until this call releases it.
    if (fd >= 0) close(fd);
}
static void jarbox_net_close_context(mbedtls_net_context *ctx,int shutdown_first) {
    jarbox_net_close_value(&ctx->fd,shutdown_first,-1);
}
void jarbox_net_close_handle(int *fd) {
    if(fd)jarbox_net_close_value(fd,1,-3);
}
int jarbox_net_shutdown_fd(int *fd, int direction) {
    pthread_mutex_lock(&jarbox_net_lock);
    int ret = fd && *fd >= 0 ? shutdown(*fd, direction) : -1;
    pthread_mutex_unlock(&jarbox_net_lock);
    return ret;
}
unsigned jarbox_net_stop_owner(JarBoxSession *owner) {
    if (!owner) return 0;
    pthread_mutex_lock(&jarbox_net_lock);
    __atomic_store_n(&owner->network_stopping, 1u, __ATOMIC_RELEASE);
    unsigned count = 0;
    for (JarBoxNetFd *p = jarbox_net_fds; p; p = p->next) {
        if (p->owner == owner) {
            shutdown(p->fd, SHUT_RDWR);
            ++count;
        }
    }
    pthread_mutex_unlock(&jarbox_net_lock);
    return count;
}
unsigned jarbox_net_release_owner(JarBoxSession *owner) {
    if (!owner) return 0;
    pthread_mutex_lock(&jarbox_net_lock);
    unsigned count = 0;
    JarBoxNetFd *detached = NULL;
    JarBoxNetFd **p = &jarbox_net_fds;
    while (*p) {
        JarBoxNetFd *entry = *p;
        if (entry->owner != owner) { p = &entry->next; continue; }
        shutdown(entry->fd, SHUT_RDWR);
        if(jbn_close(entry)) {
            // Normally impossible after worker drain; fail safe anyway.
            p=&entry->next;continue;
        }
        *p = entry->next;
        jarbox_net_index_remove(entry);
        entry->next = detached;
        detached = entry;
        ++count;
    }
    pthread_mutex_unlock(&jarbox_net_lock);
    while (detached) {
        JarBoxNetFd *next = detached->next;
        close(detached->fd);
        free(detached);
        detached = next;
    }
    return count;
}
int jarbox_net_duplicate_for_tls(int fd) {
    // TLS and the original Java socket must not both own the same integer
    // descriptor; a second close could otherwise close a different tab.
    if (fd < 0 || jarbox_net_owner_stopped(jarbox_net_scope.owner)) return -1;
    pthread_mutex_lock(&jarbox_net_lock);
    JarBoxNetFd *p = jarbox_net_find(fd);
    int copy = jarbox_net_scope.owner && (!p || p->owner != jarbox_net_scope.owner || jbn_closing(p))
               ? -1 : dup(fd);
    pthread_mutex_unlock(&jarbox_net_lock);
    return jarbox_net_register(copy);
}
/* Keep a nonblocking TCP listener leased across poll and accept. */
int jarbox_net_accept_tcp(JarBoxSession *owner,int *listener,int *accepted) {
    JarBoxNetLease lease;
    if(!accepted || !jarbox_net_acquire(owner,listener,&lease))return -1;
    int type=0; socklen_t size=sizeof(type);
    int result=-1;
    if(getsockopt(lease.fd,SOL_SOCKET,SO_TYPE,&type,&size)!=0)goto done;
    if(type!=SOCK_STREAM){result=-2;goto done;}
    int flags=fcntl(lease.fd,F_GETFL);
    if(flags<0 || !(flags&O_NONBLOCK))goto done;
    struct pollfd p={lease.fd,POLLIN,0};
    int ready=poll(&p,1,100);
    if(ready==0 || (ready<0 && errno==EINTR)){result=1;goto done;}
    if(ready<0 || (p.revents&POLLNVAL) || !(p.revents&POLLIN))goto done;
    int fd=(int)accept(lease.fd,NULL,NULL);
    if(fd<0) {
        if(errno==EINTR || errno==EAGAIN || errno==EWOULDBLOCK || errno==ECONNABORTED)result=1;
        goto done;
    }
    // Darwin may inherit O_NONBLOCK from the listener; Linux does not.
    // VmSock starts with non_block=0, so normalize the accepted descriptor
    // before publishing it, without changing the listener's flags.
    int child_flags=fcntl(fd,F_GETFL);
    if(child_flags<0 || ((child_flags&O_NONBLOCK) &&
       fcntl(fd,F_SETFL,child_flags&~O_NONBLOCK)<0)) {
        int saved=errno;close(fd);errno=saved;goto done;
    }
    JarBoxNetScope prior=jarbox_net_scope_enter(owner,0);
    fd=jarbox_net_register(fd);
    jarbox_net_scope_leave(prior);
    if(fd<0)goto done;
    pthread_mutex_lock(&jarbox_net_lock);
    JarBoxNetFd *entry=lease.entry;
    int live=*listener==lease.fd && (!entry || !jbn_closing(entry)) &&
             !jarbox_net_owner_stopped(owner);
    if(live){*accepted=fd;result=0;}
    pthread_mutex_unlock(&jarbox_net_lock);
    if(!live)jarbox_net_close_value(&fd,1,-1);
done:
    if(result==1) {
        pthread_mutex_lock(&jarbox_net_lock);
        JarBoxNetFd *entry=lease.entry;
        if(*listener!=lease.fd || (entry && jbn_closing(entry)) ||
           jarbox_net_owner_stopped(owner))result=-1;
        pthread_mutex_unlock(&jarbox_net_lock);
    }
    jarbox_net_release(&lease);
    return result;
}
static int64_t jarbox_net_now_ms(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return -1;
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}
static int64_t jarbox_net_connect_deadline(void) {
    return jarbox_net_scope.timeout_ms > 0 ?
           jarbox_net_now_ms() + jarbox_net_scope.timeout_ms : 0;
}
static int jarbox_net_connect_fd(int fd, const struct sockaddr *addr, socklen_t len,
                                 int64_t deadline) {
    if (!jarbox_net_scope.owner) return connect(fd, addr, len);
    if (jarbox_net_owner_stopped(jarbox_net_scope.owner) || jarbox_net_open_cancelled()) { errno = ECANCELED; return -1; }
    if (deadline && jarbox_net_now_ms() >= deadline) { errno = ETIMEDOUT; return -1; }
    int flags = fcntl(fd, F_GETFL);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) return -1;
    int ret = connect(fd, addr, len);
    if (ret < 0 && (errno == EINPROGRESS || errno == EALREADY || errno == EINTR)) {
        for (;;) {
            if (jarbox_net_owner_stopped(jarbox_net_scope.owner) || jarbox_net_open_cancelled()) {
                errno = ECANCELED;
                break;
            }
            int wait = 100;
            if (deadline) {
                int64_t left = deadline - jarbox_net_now_ms();
                if (left <= 0) { errno = ETIMEDOUT; break; }
                if (left < wait) wait = (int)left;
            }
            struct pollfd p = { fd, POLLOUT, 0 };
            int n = poll(&p, 1, wait);
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) break;
            if (!n) continue;
            int error = 0;
            socklen_t size = sizeof(error);
            if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) < 0) break;
            if (error) { errno = error; break; }
            ret = 0;
            break;
        }
    }
    if (jarbox_net_owner_stopped(jarbox_net_scope.owner) || jarbox_net_open_cancelled()) { ret = -1; errno = ECANCELED; }
    int saved = errno;
    if (fcntl(fd, F_SETFL, flags) < 0 && ret == 0) { ret = -1; saved = errno; }
    errno = saved;
    return ret;
}
#else
int jarbox_net_http_begin(JarBoxSession *owner, int c, int r) { (void)owner; return c || r ? -1 : 0; }
int jarbox_net_http_end(JarBoxSession *owner) { (void)owner; return 0; }
int jarbox_net_http_status(void) { return 0; }
int jarbox_net_http_read_ms(void) { return 0; }
int jarbox_net_http_fail(int kind, int *fd) { (void)kind; (void)fd; return 0; }
JarBoxNetScope jarbox_net_scope_enter(JarBoxSession *owner, int timeout_ms) {
    (void)owner; (void)timeout_ms; JarBoxNetScope prior = {0}; return prior;
}
void jarbox_net_scope_leave(JarBoxNetScope prior) { (void)prior; }
int jarbox_net_open_begin(int *fd) {if(!fd||*fd!=-1)return 0;*fd=-2;return 1;}
void jarbox_net_scope_opening(int *fd) {(void)fd;}
int jarbox_net_open_finish(JarBoxSession *owner,int *fd,int *candidate,int success) {
    (void)owner;
    if(!fd||*fd!=-2)return 0;
    if(success&&candidate&&*candidate>=0){*fd=*candidate;*candidate=-1;return 1;}
    *fd=-1;return 0;
}
void jarbox_net_close_handle(int *fd) {
    if(!fd)return;
    if(*fd>=0){shutdown(*fd,2);close(*fd);}
    *fd=-3;
}
unsigned jarbox_net_stop_owner(JarBoxSession *owner) { (void)owner; return 0; }
unsigned jarbox_net_release_owner(JarBoxSession *owner) { (void)owner; return 0; }
int jarbox_net_duplicate_for_tls(int fd) { return fd; }
int jarbox_net_acquire(JarBoxSession *owner,int *fd,JarBoxNetLease *lease) {
    (void)owner;*lease=(JarBoxNetLease){fd?*fd:-1,NULL};return lease->fd>=0;
}
void jarbox_net_ping_mark(JarBoxSession *owner,const JarBoxNetLease *lease) {(void)owner;(void)lease;}
int jarbox_net_ping_ms(JarBoxSession *owner,int reset) {(void)owner;(void)reset;return -1;}
void jarbox_net_release(JarBoxNetLease *lease) {*lease=(JarBoxNetLease){-1,NULL};}
int jarbox_net_shutdown_fd(int *fd, int direction) {
    return fd && *fd >= 0 ? shutdown(*fd, direction) : -1;
}
int jarbox_net_accept_tcp(JarBoxSession *owner,int *listener,int *accepted) {
    (void)owner;(void)listener;(void)accepted;return -2;
}
#define jarbox_net_register(fd) (fd)
#define jarbox_net_socket(family,type,protocol) ((int)socket(family,type,protocol))
#define jarbox_net_connect_deadline() 0
#define jarbox_net_connect_fd(fd,addr,len,deadline) connect(fd,addr,len)
static void jarbox_net_close_context(mbedtls_net_context *ctx, int shutdown_first) {
    if (ctx->fd < 0) return;
    if (shutdown_first) shutdown(ctx->fd, 2);
    close(ctx->fd); ctx->fd = -1;
}
#endif
/* JARBOX_NET_LIFECYCLE_END */

/*
 * Prepare for using the sockets interface
 */
static int net_prepare( void )
{
#if ( defined(_WIN32) || defined(_WIN32_WCE) ) && !defined(EFIX64) && \
    !defined(EFI32)
    WSADATA wsaData;

    if( wsa_init_done == 0 )
    {
        if( WSAStartup( MAKEWORD(2,0), &wsaData ) != 0 )
            return( MBEDTLS_ERR_NET_SOCKET_FAILED );

        wsa_init_done = 1;
    }
#else
#if !defined(EFIX64) && !defined(EFI32)
    signal( SIGPIPE, SIG_IGN );
#endif
#endif
    return( 0 );
}

/*
 * Initialize a context
 */
void mbedtls_net_init( mbedtls_net_context *ctx )
{
    ctx->fd = -1;
}

/*
 * Initiate a TCP connection with host:port and the given protocol
 */
int mbedtls_net_connect( mbedtls_net_context *ctx, const char *host,
                         const char *port, int proto )
{
    int ret;
    struct addrinfo hints, *addr_list, *cur;

    if( ( ret = net_prepare() ) != 0 )
        return( ret );

    /* Do name resolution with both IPv6 and IPv4 */
    memset( &hints, 0, sizeof( hints ) );
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = proto == MBEDTLS_NET_PROTO_UDP ? SOCK_DGRAM : SOCK_STREAM;
    hints.ai_protocol = proto == MBEDTLS_NET_PROTO_UDP ? IPPROTO_UDP : IPPROTO_TCP;

    if( getaddrinfo( host, port, &hints, &addr_list ) != 0 )
        return( MBEDTLS_ERR_NET_UNKNOWN_HOST );

    /* Try the sockaddrs until a connection succeeds */
    const int64_t deadline = jarbox_net_connect_deadline();
    ret = MBEDTLS_ERR_NET_UNKNOWN_HOST;
    for( cur = addr_list; cur != NULL; cur = cur->ai_next )
    {
        ctx->fd = jarbox_net_socket(cur->ai_family, cur->ai_socktype,
                                    cur->ai_protocol);
        if( ctx->fd < 0 )
        {
            ret = MBEDTLS_ERR_NET_SOCKET_FAILED;
            continue;
        }

        if( jarbox_net_connect_fd(ctx->fd, cur->ai_addr, MSVC_INT_CAST cur->ai_addrlen, deadline) == 0 )
        {
            ret = 0;
            break;
        }

        int saved_errno = errno;
        int timed_out = saved_errno == ETIMEDOUT;
        jarbox_net_close_context(ctx, 0);
        errno = saved_errno;
        ret = timed_out ? MBEDTLS_ERR_SSL_TIMEOUT : MBEDTLS_ERR_NET_CONNECT_FAILED;
        if (timed_out) {
            jarbox_net_http_fail(1, NULL);
            break;
        }
    }

    freeaddrinfo( addr_list );

    return( ret );
}

/*
 * Create a listening socket on bind_ip:port
 */
int mbedtls_net_bind( mbedtls_net_context *ctx, const char *bind_ip, const char *port, int proto )
{
    int n, ret;
    struct addrinfo hints, *addr_list, *cur;

    if( ( ret = net_prepare() ) != 0 )
        return( ret );

    /* Bind to IPv6 and/or IPv4, but only in the desired protocol */
    memset( &hints, 0, sizeof( hints ) );
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = proto == MBEDTLS_NET_PROTO_UDP ? SOCK_DGRAM : SOCK_STREAM;
    hints.ai_protocol = proto == MBEDTLS_NET_PROTO_UDP ? IPPROTO_UDP : IPPROTO_TCP;
    if( bind_ip == NULL )
        hints.ai_flags = AI_PASSIVE;

    if( getaddrinfo( bind_ip, port, &hints, &addr_list ) != 0 )
        return( MBEDTLS_ERR_NET_UNKNOWN_HOST );

    /* Try the sockaddrs until a binding succeeds */
    ret = MBEDTLS_ERR_NET_UNKNOWN_HOST;
    for( cur = addr_list; cur != NULL; cur = cur->ai_next )
    {
        ctx->fd = jarbox_net_socket(cur->ai_family, cur->ai_socktype,
                                    cur->ai_protocol);
        if( ctx->fd < 0 )
        {
            ret = MBEDTLS_ERR_NET_SOCKET_FAILED;
            continue;
        }

        n = 1;
        if( setsockopt( ctx->fd, SOL_SOCKET, SO_REUSEADDR,
                        (const char *) &n, sizeof( n ) ) != 0 )
        {
            jarbox_net_close_context(ctx, 0);
            ret = MBEDTLS_ERR_NET_SOCKET_FAILED;
            continue;
        }

        if( bind( ctx->fd, cur->ai_addr, MSVC_INT_CAST cur->ai_addrlen ) != 0 )
        {
            jarbox_net_close_context(ctx, 0);
            ret = MBEDTLS_ERR_NET_BIND_FAILED;
            continue;
        }

        /* Listen only makes sense for TCP */
        if( proto == MBEDTLS_NET_PROTO_TCP )
        {
            if( listen( ctx->fd, MBEDTLS_NET_LISTEN_BACKLOG ) != 0 )
            {
                jarbox_net_close_context(ctx, 0);
                ret = MBEDTLS_ERR_NET_LISTEN_FAILED;
                continue;
            }
        }

        /* Bind was successful */
        ret = 0;
        break;
    }

    freeaddrinfo( addr_list );

    return( ret );

}

#if ( defined(_WIN32) || defined(_WIN32_WCE) ) && !defined(EFIX64) && \
    !defined(EFI32)
/*
 * Check if the requested operation would be blocking on a non-blocking socket
 * and thus 'failed' with a negative return value.
 */
static int net_would_block( const mbedtls_net_context *ctx )
{
    ((void) ctx);
    return( WSAGetLastError() == WSAEWOULDBLOCK );
}
#else
/*
 * Check if the requested operation would be blocking on a non-blocking socket
 * and thus 'failed' with a negative return value.
 *
 * Note: on a blocking socket this function always returns 0!
 */
static int net_would_block( const mbedtls_net_context *ctx )
{
    /*
     * Never return 'WOULD BLOCK' on a non-blocking socket
     */
    if( ( fcntl( ctx->fd, F_GETFL ) & O_NONBLOCK ) != O_NONBLOCK )
        return( 0 );

    switch( errno )
    {
#if defined EAGAIN
        case EAGAIN:
#endif
#if defined EWOULDBLOCK && EWOULDBLOCK != EAGAIN
        case EWOULDBLOCK:
#endif
            return( 1 );
    }
    return( 0 );
}
#endif /* ( _WIN32 || _WIN32_WCE ) && !EFIX64 && !EFI32 */

/*
 * Accept a connection from a remote client
 */
int mbedtls_net_accept( mbedtls_net_context *bind_ctx,
                        mbedtls_net_context *client_ctx,
                        void *client_ip, size_t buf_size, size_t *ip_len )
{
    int ret;
    int type;

    struct sockaddr_storage client_addr;

#if defined(__socklen_t_defined) || defined(_SOCKLEN_T) ||  \
    defined(_SOCKLEN_T_DECLARED) || defined(__DEFINED_socklen_t)
    socklen_t n = (socklen_t) sizeof( client_addr );
    socklen_t type_len = (socklen_t) sizeof( type );
#else
    int n = (int) sizeof( client_addr );
    int type_len = (int) sizeof( type );
#endif

    /* Is this a TCP or UDP socket? */
    if( getsockopt( bind_ctx->fd, SOL_SOCKET, SO_TYPE,
                    (void *) &type, &type_len ) != 0 ||
        ( type != SOCK_STREAM && type != SOCK_DGRAM ) )
    {
        return( MBEDTLS_ERR_NET_ACCEPT_FAILED );
    }

    if( type == SOCK_STREAM )
    {
        /* TCP: actual accept() */
        ret = client_ctx->fd = jarbox_net_register((int)accept(bind_ctx->fd,
                                             (struct sockaddr *)&client_addr, &n));
    }
    else
    {
        /* UDP: wait for a message, but keep it in the queue */
        char buf[1] = { 0 };

        ret = (int) recvfrom( bind_ctx->fd, buf, sizeof( buf ), MSG_PEEK,
                        (struct sockaddr *) &client_addr, &n );

#if defined(_WIN32)
        if( ret == SOCKET_ERROR &&
            WSAGetLastError() == WSAEMSGSIZE )
        {
            /* We know buf is too small, thanks, just peeking here */
            ret = 0;
        }
#endif
    }

    if( ret < 0 )
    {
        if( net_would_block( bind_ctx ) != 0 )
            return( MBEDTLS_ERR_SSL_WANT_READ );

        return( MBEDTLS_ERR_NET_ACCEPT_FAILED );
    }

    /* UDP: hijack the listening socket to communicate with the client,
     * then bind a new socket to accept new connections */
    if( type != SOCK_STREAM )
    {
        struct sockaddr_storage local_addr;
        int one = 1;

        if( connect( bind_ctx->fd, (struct sockaddr *) &client_addr, n ) != 0 )
            return( MBEDTLS_ERR_NET_ACCEPT_FAILED );

        client_ctx->fd = bind_ctx->fd;
        bind_ctx->fd   = -1; /* In case we exit early */

        n = sizeof( struct sockaddr_storage );
        if( getsockname( client_ctx->fd,
                         (struct sockaddr *) &local_addr, &n ) != 0 ||
            ( bind_ctx->fd = jarbox_net_socket(local_addr.ss_family,
                                           SOCK_DGRAM, IPPROTO_UDP) ) < 0 ||
            setsockopt( bind_ctx->fd, SOL_SOCKET, SO_REUSEADDR,
                        (const char *) &one, sizeof( one ) ) != 0 )
        {
            return( MBEDTLS_ERR_NET_SOCKET_FAILED );
        }

        if( bind( bind_ctx->fd, (struct sockaddr *) &local_addr, n ) != 0 )
        {
            return( MBEDTLS_ERR_NET_BIND_FAILED );
        }
    }

    if( client_ip != NULL )
    {
        if( client_addr.ss_family == AF_INET )
        {
            struct sockaddr_in *addr4 = (struct sockaddr_in *) &client_addr;
            *ip_len = sizeof( addr4->sin_addr.s_addr );

            if( buf_size < *ip_len )
                return( MBEDTLS_ERR_NET_BUFFER_TOO_SMALL );

            memcpy( client_ip, &addr4->sin_addr.s_addr, *ip_len );
        }
        else
        {
            struct sockaddr_in6 *addr6 = (struct sockaddr_in6 *) &client_addr;
            *ip_len = sizeof( addr6->sin6_addr.s6_addr );

            if( buf_size < *ip_len )
                return( MBEDTLS_ERR_NET_BUFFER_TOO_SMALL );

            memcpy( client_ip, &addr6->sin6_addr.s6_addr, *ip_len);
        }
    }

    return( 0 );
}

/*
 * Set the socket blocking or non-blocking
 */
int mbedtls_net_set_block( mbedtls_net_context *ctx )
{
#if ( defined(_WIN32) || defined(_WIN32_WCE) ) && !defined(EFIX64) && \
    !defined(EFI32)
    u_long n = 0;
    return( ioctlsocket( ctx->fd, FIONBIO, &n ) );
#else
    return( fcntl( ctx->fd, F_SETFL, fcntl( ctx->fd, F_GETFL ) & ~O_NONBLOCK ) );
#endif
}

int mbedtls_net_set_nonblock( mbedtls_net_context *ctx )
{
#if ( defined(_WIN32) || defined(_WIN32_WCE) ) && !defined(EFIX64) && \
    !defined(EFI32)
    u_long n = 1;
    return( ioctlsocket( ctx->fd, FIONBIO, &n ) );
#else
    return( fcntl( ctx->fd, F_SETFL, fcntl( ctx->fd, F_GETFL ) | O_NONBLOCK ) );
#endif
}

/*
 * Portable usleep helper
 */
void mbedtls_net_usleep( unsigned long usec )
{
#if defined(_WIN32)
    Sleep( ( usec + 999 ) / 1000 );
#else
    struct timeval tv;
    tv.tv_sec  = usec / 1000000;
#if defined(__unix__) || defined(__unix) || \
    ( defined(__APPLE__) && defined(__MACH__) )
    tv.tv_usec = (suseconds_t) usec % 1000000;
#else
    tv.tv_usec = usec % 1000000;
#endif
    select( 0, NULL, NULL, NULL, &tv );
#endif
}

/*
 * Read at most 'len' characters
 */
int mbedtls_net_recv( void *ctx, unsigned char *buf, size_t len )
{
    int ret;
    int fd = ((mbedtls_net_context *) ctx)->fd;

    if( fd < 0 )
        return( MBEDTLS_ERR_NET_INVALID_CONTEXT );

    ret = (int) read( fd, buf, len );

    if( ret < 0 )
    {
        if( net_would_block( ctx ) != 0 )
            return( MBEDTLS_ERR_SSL_WANT_READ );

#if ( defined(_WIN32) || defined(_WIN32_WCE) ) && !defined(EFIX64) && \
    !defined(EFI32)
        if( WSAGetLastError() == WSAECONNRESET )
            return( MBEDTLS_ERR_NET_CONN_RESET );
#else
        if( errno == EPIPE || errno == ECONNRESET )
            return( MBEDTLS_ERR_NET_CONN_RESET );

        if( errno == EINTR )
            return( MBEDTLS_ERR_SSL_WANT_READ );
#endif

        return( MBEDTLS_ERR_NET_RECV_FAILED );
    }

    return( ret );
}

/*
 * Read at most 'len' characters, blocking for at most 'timeout' ms
 */
#if defined(__APPLE__) || defined(__linux__)
static int jarbox_net_recv_ready(int fd,unsigned char *buf,size_t len) {
    int n=(int)recv(fd,buf,len,MSG_DONTWAIT);
    if(n>=0)return n;
    if(errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR)return MBEDTLS_ERR_SSL_WANT_READ;
    if(errno==EBADF || errno==ENOTSOCK)return MBEDTLS_ERR_NET_INVALID_CONTEXT;
    if(errno==ECONNRESET || errno==EPIPE)return MBEDTLS_ERR_NET_CONN_RESET;
    return MBEDTLS_ERR_NET_RECV_FAILED;
}
#endif
int jarbox_net_recv_now(void *ctx,unsigned char *buf,size_t len) {
#if defined(__APPLE__) || defined(__linux__)
    int fd=((mbedtls_net_context *)ctx)->fd;
    if(fd<0)return MBEDTLS_ERR_NET_INVALID_CONTEXT;
    if(!len)return 0;
    return jarbox_net_recv_ready(fd,buf,len);
#else
    return mbedtls_net_recv(ctx,buf,len);
#endif
}
int mbedtls_net_recv_timeout( void *ctx, unsigned char *buf, size_t len,
                      uint32_t timeout )
{
    int ret;
    int fd = ((mbedtls_net_context *) ctx)->fd;

    if( fd < 0 )
        return( MBEDTLS_ERR_NET_INVALID_CONTEXT );

#if defined(__APPLE__) || defined(__linux__)
    /* select/FD_SET cannot safely represent high-numbered descriptors.
     * Multi-session MIDlets can own many sockets/files. poll also reports
     * HUP/ERR so the ordinary recv path can return EOF or the real error. */
    if (!len) return 0;
    ret=jarbox_net_recv_ready(fd,buf,len);
    if(ret!=MBEDTLS_ERR_SSL_WANT_READ)return ret;
    struct pollfd waitfd = { fd, POLLIN, 0 };
    int delay = timeout == 0 ? -1 :
                timeout > INT_MAX ? INT_MAX : (int)timeout;
    ret = poll(&waitfd, 1, delay);
    if (ret > 0 && (waitfd.revents & POLLNVAL))
        return( MBEDTLS_ERR_NET_INVALID_CONTEXT );
#else
    struct timeval tv;
    fd_set read_fds;
    FD_ZERO( &read_fds );
    FD_SET( fd, &read_fds );

    tv.tv_sec  = timeout / 1000;
    tv.tv_usec = ( timeout % 1000 ) * 1000;

    ret = select( fd + 1, &read_fds, NULL, NULL, timeout == 0 ? NULL : &tv );
#endif

    /* Zero fds ready means we timed out */
    if( ret == 0 )
        return( MBEDTLS_ERR_SSL_TIMEOUT );

    if( ret < 0 )
    {
#if ( defined(_WIN32) || defined(_WIN32_WCE) ) && !defined(EFIX64) && \
    !defined(EFI32)
        if( WSAGetLastError() == WSAEINTR )
            return( MBEDTLS_ERR_SSL_WANT_READ );
#else
        if( errno == EINTR )
            return( MBEDTLS_ERR_SSL_WANT_READ );
#endif

        return( MBEDTLS_ERR_NET_RECV_FAILED );
    }

    /* Readiness can be consumed by another reader. Never block past the
     * caller's deadline in the post-poll syscall. */
#if defined(__APPLE__) || defined(__linux__)
    return jarbox_net_recv_ready(fd,buf,len);
#else
    return( mbedtls_net_recv( ctx, buf, len ) );
#endif
}

/*
 * Write at most 'len' characters
 */
int mbedtls_net_send( void *ctx, const unsigned char *buf, size_t len )
{
    int ret;
    int fd = ((mbedtls_net_context *) ctx)->fd;

    if( fd < 0 )
        return( MBEDTLS_ERR_NET_INVALID_CONTEXT );

    ret = (int) write( fd, buf, len );

    if( ret < 0 )
    {
#if defined(__APPLE__)
        if(errno==EAGAIN || errno==EWOULDBLOCK)
            return MBEDTLS_ERR_SSL_WANT_WRITE;
#endif
        if( net_would_block( ctx ) != 0 )
            return( MBEDTLS_ERR_SSL_WANT_WRITE );

#if ( defined(_WIN32) || defined(_WIN32_WCE) ) && !defined(EFIX64) && \
    !defined(EFI32)
        if( WSAGetLastError() == WSAECONNRESET )
            return( MBEDTLS_ERR_NET_CONN_RESET );
#else
        if( errno == EPIPE || errno == ECONNRESET )
            return( MBEDTLS_ERR_NET_CONN_RESET );

        if( errno == EINTR )
            return( MBEDTLS_ERR_SSL_WANT_WRITE );
#endif

        return( MBEDTLS_ERR_NET_SEND_FAILED );
    }

    return( ret );
}

/* JARBOX_SEND_SLICE_BEGIN */
#if defined(__APPLE__) || defined(__linux__)
static int jarbox_net_send_ready(int fd,const unsigned char *buf,size_t len) {
    int flags=MSG_DONTWAIT;
#ifdef MSG_NOSIGNAL
    flags|=MSG_NOSIGNAL;
#endif
    int n=(int)send(fd,buf,len,flags);
    if(n>=0)return n;
    if(errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR)return MBEDTLS_ERR_SSL_WANT_WRITE;
    if(errno==EBADF || errno==ENOTSOCK)return MBEDTLS_ERR_NET_INVALID_CONTEXT;
    if(errno==ECONNRESET || errno==EPIPE)return MBEDTLS_ERR_NET_CONN_RESET;
    return MBEDTLS_ERR_NET_SEND_FAILED;
}
#endif
int jarbox_net_send_slice(void *ctx,const unsigned char *buf,size_t len,uint32_t timeout) {
#if defined(__APPLE__) || defined(__linux__)
    int fd=((mbedtls_net_context *)ctx)->fd;
    if(fd<0)return MBEDTLS_ERR_NET_INVALID_CONTEXT;
    if(!len)return 0;
#if defined(__APPLE__)
    // A ready descriptor is sent immediately. On Darwin a blocking
    // send may still wait after poll (e.g. competing writer); the
    // owned descriptor's SO_SNDTIMEO is the bounded safety net.
#else
    int n=jarbox_net_send_ready(fd,buf,len);
    if(n!=MBEDTLS_ERR_SSL_WANT_WRITE || !timeout)return n;
#endif
    struct pollfd p={fd,POLLOUT,0};
    int rc=poll(&p,1,timeout>INT_MAX?INT_MAX:(int)timeout);
    if(!rc || (rc<0 && errno==EINTR))return MBEDTLS_ERR_SSL_WANT_WRITE;
    if(rc<0)return MBEDTLS_ERR_NET_SEND_FAILED;
    if(p.revents&POLLNVAL)return MBEDTLS_ERR_NET_INVALID_CONTEXT;
    return jarbox_net_send_ready(fd,buf,len);
#else
    (void)timeout;
    return mbedtls_net_send(ctx,buf,len);
#endif
}
/* JARBOX_SEND_SLICE_END */

/*
 * Gracefully close the connection
 */
void mbedtls_net_free( mbedtls_net_context *ctx )
{
    jarbox_net_close_context(ctx, 1);
}

#endif /* MBEDTLS_NET_C */
