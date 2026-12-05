//
// Created by gust on 2017/9/1.
//

#include <sys/stat.h>
#include <string.h>   // NULL and possibly memcpy, memset
#include <locale.h>
#include <errno.h>
#include "jvm.h"
#if __JVM_OS_IOS__
#include <time.h>
#endif
#include "garbage.h"
#include "jvm_util.h"
#include "socket_compat.h"
#include "jarbox_net_lifecycle.h"
#include "../utils/miniz_wrapper.h"
#if defined(TREO_ENERGY_QOS) && TREO_ENERGY_QOS && __JVM_OS_IOS__
#include "../../NativeBridge/jvm_bridge.h"
#define JBN_WORKER(r) jvm_bridge_network_worker((r)->jvm->session)
#else
#define JBN_WORKER(r) ((void)0)
#endif

#if defined(__APPLE__)
extern void jvm_bridge_note_net_trace(const char *detail);
#endif

#ifdef __cplusplus
extern "C" {
#endif


#define  SOCK_OP_TYPE_NON_BLOCK   0
#define  SOCK_OP_TYPE_REUSEADDR   1
#define  SOCK_OP_TYPE_RCVBUF   2
#define  SOCK_OP_TYPE_SNDBUF   3
#define  SOCK_OP_TYPE_KEEPALIVE   4
#define  SOCK_OP_TYPE_LINGER   5
#define  SOCK_OP_TYPE_TIMEOUT   6
#define  SOCK_OP_TYPE_NODELAY   7

#define  SOCK_OP_VAL_NON_BLOCK   1
#define  SOCK_OP_VAL_BLOCK   0
#define  SOCK_OP_VAL_NON_REUSEADDR   1
#define  SOCK_OP_VAL_REUSEADDR   0


#if __JVM_OS_VS__ || __JVM_OS_MINGW__

#include <WinSock2.h>
#include <Ws2tcpip.h>

#include <wspiapi.h>

#pragma comment(lib, "Ws2_32.lib")
#else

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <unistd.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <fcntl.h>

#endif

#if __JVM_OS_VS__
#include "../utils/dirent_win.h"
#include <direct.h>
#include <io.h>
#else

#include <dirent.h>
#include "ctype.h"

#endif

#include "ssl_client.h"
#include "../utils/https/mbedtls/include/mbedtls/net_sockets.h"

#if __JVM_OS_MINGW__

#ifndef InetNtopA

c8 *inet_ntop(s32 af, const void *src, c8 *dst, socklen_t size);

#endif

#ifndef InetPtonA

s32 inet_pton(s32 af, const c8 *src, void *dst);

#endif

#endif //__JVM_OS_MINGW__

typedef struct _VmSock {
    mbedtls_net_context contex;
    //
    s32 rcv_time_out;
    u8 non_block;
    u8 reuseaddr;
    char hostname[256]; //domain name length max 253
    char hostport[6];  //port the max is 65535
#if defined(__APPLE__)
    // One-shot diagnostics stored per TCP socket rather than per VM.
    u8 net_sent_once;
    u8 net_read_once;
    u8 net_read_started_once;
    u8 net_send_error_once;
    u8 net_read_error_once;
    u8 net_available_once;
    uint64_t net_tx_bytes, net_rx_bytes, net_short_writes;
#endif
} VmSock;

#if defined(__APPLE__)
/* Log the first read attempt independently of its completion. A socket may
 * wait indefinitely by contract; do not change the game's timeout policy.
 * The local flag pairs begin/return even with multiple reader threads. */
static int jarbox_socket_note_read_begin(VmSock *sock, int wanted, int byte_mode) {
    if (wanted <= 0 || __atomic_exchange_n(&sock->net_read_started_once, 1, __ATOMIC_RELAXED)) return 0;
    char event[160];
    const s32 scoped = jarbox_net_http_read_ms();
    snprintf(event, sizeof(event), "tcp_first_read_begin:kind=%s,wanted=%d,timeout_ms=%d,nonblock=%u",
             byte_mode ? "byte" : "buffer", wanted,
             scoped > 0 ? scoped : __atomic_load_n(&sock->rcv_time_out,__ATOMIC_RELAXED), (unsigned)__atomic_load_n(&sock->non_block,__ATOMIC_RELAXED));
    jvm_bridge_note_net_trace(event);
    return 1;
}
static void jarbox_socket_note_read_return(int first, int result) {
    if (!first) return;
    char event[96];
    snprintf(event, sizeof(event), "tcp_first_read_native_return:result=%d", result);
    jvm_bridge_note_net_trace(event);
}
static void jarbox_socket_note_io(VmSock *sock, int reading, int wanted, int result, int byte_mode) {
    u8 *success = reading ? &sock->net_read_once : &sock->net_sent_once;
    u8 *failure = reading ? &sock->net_read_error_once : &sock->net_send_error_once;
    // Counts describe transport I/O, never the payload. Only the prelude
    // port needs these extra counters; retain old diagnostics everywhere.
    if (sock->hostport[0] == '2' && strcmp(sock->hostport, "2024") == 0) {
        if (result > 0)
            __atomic_fetch_add(reading ? &sock->net_rx_bytes : &sock->net_tx_bytes,
                               (uint64_t)result, __ATOMIC_RELAXED);
        if (!reading && result >= 0 && result < wanted)
            __atomic_fetch_add(&sock->net_short_writes, 1, __ATOMIC_RELAXED);
    }
    if (result > 0 && !__atomic_exchange_n(success, 1, __ATOMIC_RELAXED)) {
        char event[128];
        snprintf(event, sizeof(event), "tcp_first_%s:kind=%s,wanted=%d,actual=%d",
                 reading ? "read" : "write", byte_mode ? "byte" : "buffer", wanted, result);
        jvm_bridge_note_net_trace(event);
    } else if (result < 0 && !__atomic_exchange_n(failure, 1, __ATOMIC_RELAXED)) {
        char event[96];
        snprintf(event, sizeof(event), "tcp_%s_error:kind=%s,result=%d",
                 reading ? "read" : "write", byte_mode ? "byte" : "buffer", result);
        jvm_bridge_note_net_trace(event);
    }
}
#endif

//=================================  socket  ====================================
s32 sock_option(VmSock *vmsock, s32 opType, s32 opValue, s32 opValue2) {
    if (!vmsock || vmsock->contex.fd < 0) return -1;
    s32 ret = 0;
    switch (opType) {
        case SOCK_OP_TYPE_NON_BLOCK: {// blocking setting
            ret = opValue ? mbedtls_net_set_nonblock(&vmsock->contex)
                          : mbedtls_net_set_block(&vmsock->contex);
            if (ret == 0) vmsock->non_block = opValue != 0;
            break;
        }
        case SOCK_OP_TYPE_REUSEADDR: {//
            // SocketNative.VAL_REUSEADDR is 0, VAL_NON_REUSEADDR is 1.
            s32 x = opValue == 0;
            ret = setsockopt(vmsock->contex.fd, SOL_SOCKET, SO_REUSEADDR, (c8 *) &x, sizeof(x));
            if (ret == 0) vmsock->reuseaddr = x;
            break;
        }
        case SOCK_OP_TYPE_RCVBUF: {// buffer configuration
            s32 nVal = opValue;// set to opValue K
            ret = setsockopt(vmsock->contex.fd, SOL_SOCKET, SO_RCVBUF, (const c8 *) &nVal, sizeof(nVal));
            break;
        }
        case SOCK_OP_TYPE_SNDBUF: {// buffer configuration
            s32 nVal = opValue;// set to opValue K
            ret = setsockopt(vmsock->contex.fd, SOL_SOCKET, SO_SNDBUF, (const c8 *) &nVal, sizeof(nVal));
            break;
        }
        case SOCK_OP_TYPE_TIMEOUT: {
            if (opValue < 0) return -1;
#if __JVM_OS_MINGW__ || __JVM_OS_VS__
            s32 nTime = opValue;
            ret = setsockopt(vmsock->contex.fd, SOL_SOCKET, SO_RCVTIMEO, (const c8 *) &nTime, sizeof(nTime));
#else
            struct timeval timeout = {opValue / 1000, (opValue % 1000) * 1000};
            ret = setsockopt(vmsock->contex.fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
#endif
            if (ret == 0) vmsock->rcv_time_out = opValue;
            break;
        }
        case SOCK_OP_TYPE_LINGER: {
            // Linger must not overwrite the receive timeout of a live game
            // socket: the old SO_RCVTIMEO mapping could stall packet reads.
            struct linger setting;
            setting.l_onoff = opValue != 0;
            setting.l_linger = opValue2 > 0 ? opValue2 : 0;
            ret = setsockopt(vmsock->contex.fd, SOL_SOCKET, SO_LINGER,
                             (const c8 *)&setting, sizeof(setting));
            break;
        }
        case SOCK_OP_TYPE_KEEPALIVE: {
            s32 enabled = opValue != 0;
            ret = setsockopt(vmsock->contex.fd, SOL_SOCKET, SO_KEEPALIVE,
                             (const c8 *)&enabled, sizeof(enabled));
            break;
        }
        case SOCK_OP_TYPE_NODELAY: {
            s32 enabled = opValue != 0;
            ret = setsockopt(vmsock->contex.fd, IPPROTO_TCP, TCP_NODELAY,
                             (const c8 *)&enabled, sizeof(enabled));
            break;
        }
        default: ret = -1; break;
    }
    return ret;
}


s32 sock_get_option(VmSock *vmsock, s32 opType) {
    if (!vmsock || vmsock->contex.fd < 0) return -1;
    s32 ret = 0;
    socklen_t len;

    switch (opType) {
        case SOCK_OP_TYPE_NON_BLOCK: {// blocking configuration
#if __JVM_OS_MINGW__ || __JVM_OS_VS__
            // FIONBIO is a setter on Winsock, not a query.
            ret = vmsock->non_block != 0;
#else
            s32 flags;
            if ((flags = fcntl(vmsock->contex.fd, F_GETFL, NULL)) < 0) {
                ret = -1;
            } else {
                ret = (flags & O_NONBLOCK) != 0;
            }
#endif
            break;
        }
        case SOCK_OP_TYPE_REUSEADDR: {//
            len = sizeof(ret);
            if (getsockopt(vmsock->contex.fd, SOL_SOCKET, SO_REUSEADDR, (void *) &ret, &len) != 0) ret = -1;

            break;
        }
        case SOCK_OP_TYPE_RCVBUF: {
            len = sizeof(ret);
            if (getsockopt(vmsock->contex.fd, SOL_SOCKET, SO_RCVBUF, (void *) &ret, &len) != 0) ret = -1;
            break;
        }
        case SOCK_OP_TYPE_SNDBUF: {// buffer configuration
            len = sizeof(ret);
            if (getsockopt(vmsock->contex.fd, SOL_SOCKET, SO_SNDBUF, (void *) &ret, &len) != 0) ret = -1;
            break;
        }
        case SOCK_OP_TYPE_TIMEOUT: {

#if __JVM_OS_MINGW__ || __JVM_OS_VS__
            len = sizeof(ret);
            if (getsockopt(vmsock->contex.fd, SOL_SOCKET, SO_RCVTIMEO, (void *) &ret, &len) != 0) ret = -1;
#else
            struct timeval timeout = {0, 0};
            len = sizeof(timeout);
            if (getsockopt(vmsock->contex.fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, &len) != 0)
                ret = -1;
            else ret = timeout.tv_sec * 1000 + timeout.tv_usec / 1000;
#endif
            break;
        }
        case SOCK_OP_TYPE_LINGER: {
            struct linger setting = {0};
            len = sizeof(setting);
            if (getsockopt(vmsock->contex.fd, SOL_SOCKET, SO_LINGER,
                           (void *)&setting, &len) != 0) {
                ret = -1;
            } else {
                ret = setting.l_onoff ? setting.l_linger : -1;
            }
            break;
        }
        case SOCK_OP_TYPE_KEEPALIVE: {
            len = sizeof(ret);
            if (getsockopt(vmsock->contex.fd, SOL_SOCKET, SO_KEEPALIVE,
                           (void *)&ret, &len) != 0) {
                ret = -1;
            } else {
                // Darwin returns SO_KEEPALIVE's flag bit (0x0008), while
                // Linux usually returns 1. Java ME exposes a boolean 0/1.
                ret = ret != 0 ? 1 : 0;
            }
            break;
        }
        case SOCK_OP_TYPE_NODELAY: {
            len = sizeof(ret);
            if (getsockopt(vmsock->contex.fd, IPPROTO_TCP, TCP_NODELAY,
                           (void *)&ret, &len) != 0) ret = -1;
            else ret = ret != 0;
            break;
        }
        default: ret = -1; break;
    }
    return ret;
}


s32 host_2_ip(c8 *hostname, c8 *buf, s32 buflen) {
#if __JVM_OS_VS__ || __JVM_OS_MINGW__
    WSADATA wsaData;
    WSAStartup(MAKEWORD(1, 1), &wsaData);
#endif  /*  WIN32  */
    // Numeric IPv4/IPv6 endpoints need no resolver round trip. Scoped
    // IPv6 and host names retain the OS resolver path.
    struct in_addr numeric4;
    struct in6_addr numeric6;
    if(inet_pton(AF_INET,hostname,&numeric4)==1)
        return inet_ntop(AF_INET,&numeric4,buf,buflen)?0:-1;
    if(inet_pton(AF_INET6,hostname,&numeric6)==1)
        return inet_ntop(AF_INET6,&numeric6,buf,buflen)?0:-1;
    struct addrinfo hints;
    struct addrinfo *result, *rp;
    s32 s;
    struct sockaddr_in *ipv4;
    struct sockaddr_in6 *ipv6;

    /* Obtain address(es) matching host/port */
    memset(&hints, 0, sizeof(struct addrinfo));
    hints.ai_family = AF_UNSPEC;    /* Allow IPv4 or IPv6 */
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_CANONNAME;
    hints.ai_protocol = IPPROTO_TCP;

    s = getaddrinfo(hostname, NULL, &hints, &result);
    if (s != 0) {
        jvm_printf("getaddrinfo: %s\n", gai_strerror(s));
        return -1;
    }

    int found = 0;
    for (rp = result; rp != NULL; rp = rp->ai_next) {
        switch (rp->ai_family) {
            case AF_INET:
                ipv4 = (struct sockaddr_in *) rp->ai_addr;
                if (inet_ntop(rp->ai_family, &ipv4->sin_addr, buf, buflen)) found = 1;
                break;
            case AF_INET6:
                ipv6 = (struct sockaddr_in6 *) rp->ai_addr;
                if (inet_ntop(rp->ai_family, &ipv6->sin6_addr, buf, buflen)) found = 1;
                break;
        }

        //printf("[IPv%d]%s\n", rp->ai_family == AF_INET ? 4 : 6, buf);
    }

    /* No longer needed */
    freeaddrinfo(result);
    return found ? 0 : -1;
}


// Java native handles and C strings are byte arrays, not arbitrary objects.
// Reject truncated, wrong-type and unterminated arrays before dereferencing.
static int jarbox_net_byte_array(Instance *a, s32 minimum) {
    return a && a->mb.type == MEM_TYPE_ARR && a->mb.arr_type_index == DATATYPE_BYTE &&
           a->arr_length >= minimum && (a->arr_length == 0 || a->arr_body);
}
static int jarbox_net_c_string(Instance *a, s32 minimum, size_t maximum) {
    return jarbox_net_byte_array(a, minimum) && a->arr_length > 0 &&
           (size_t)a->arr_length <= maximum &&
           a->arr_body[a->arr_length - 1] == '\0' &&
           memchr(a->arr_body, '\0', (size_t)a->arr_length - 1) == NULL;
}

extern s32 os_mkdir(const c8 *path);
//=================================  native  ====================================


s32 org_mini_net_SocketNative_open0(Runtime *runtime, JClass *clazz) {
    RuntimeStack *stack = runtime->stack;
    jthread_block_enter(runtime);
    Instance *vmarr = jarray_create_by_type_index(runtime, sizeof(VmSock), DATATYPE_BYTE);
    if (vmarr) mbedtls_net_init(&((VmSock *)vmarr->arr_body)->contex);
    jthread_block_exit(runtime);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_open0  \n");
#endif
    push_ref(stack, vmarr);
    return 0;
}

s32 org_mini_net_SocketNative_bind0(Runtime *runtime, JClass *clazz) {
    RuntimeStack *stack = runtime->stack;
    Instance *vmarr = localvar_getRefer(runtime->localvar, 0);
    Instance *host = localvar_getRefer(runtime->localvar, 1);
    Instance *port = localvar_getRefer(runtime->localvar, 2);
    s32 proto = localvar_getInt(runtime->localvar, 3);
    s32 ret = -1;
    if (jarbox_net_byte_array(vmarr, sizeof(VmSock)) &&
        jarbox_net_c_string(host, 1, sizeof(((VmSock *)0)->hostname)) &&
        jarbox_net_c_string(port, 2, sizeof(((VmSock *)0)->hostport))) {
        VmSock *vmsock = (VmSock *) vmarr->arr_body;
        mbedtls_net_context *ctx = &vmsock->contex;
        if (!jarbox_net_open_begin(&ctx->fd)) { push_int(stack, -1); return 0; }
        mbedtls_net_context candidate;mbedtls_net_init(&candidate);
        jthread_block_enter(runtime);
        JarBoxNetScope prior = jarbox_net_scope_enter(runtime->jvm->session, 0);
        jarbox_net_scope_opening(&ctx->fd);
        ret = mbedtls_net_bind(&candidate, strlen(host->arr_body) == 0 ? NULL : host->arr_body, port->arr_body, proto);
        if (ret >= 0) ret = mbedtls_net_set_nonblock(&candidate);
        if (!jarbox_net_open_finish(runtime->jvm->session,&ctx->fd,&candidate.fd,ret>=0)) {
            if(ret>=0)ret=-1;
            mbedtls_net_free(&candidate);
        }
        jarbox_net_scope_leave(prior);
        jthread_block_exit(runtime);
#if _JVM_DEBUG_LOG_LEVEL > 5
        invoke_deepth(runtime);
        jvm_printf("org_mini_net_SocketNative_open0  \n");
#endif
    }
    push_int(stack, ret < 0 ? -1 : 0);
    return 0;
}

s32 org_mini_net_SocketNative_accept0(Runtime *runtime, JClass *clazz) {
    Instance *vmarr = localvar_getRefer(runtime->localvar, 0);
    if (jarbox_net_byte_array(vmarr, sizeof(VmSock))) {
        mbedtls_net_context *ctx = &((VmSock *) vmarr->arr_body)->contex;
        Instance *cltarr = jarray_create_by_type_index(runtime, sizeof(VmSock), DATATYPE_BYTE);
        if (!cltarr) { push_ref(runtime->stack, NULL); return 0; }
        VmSock *cltsock = (VmSock *) cltarr->arr_body;
        mbedtls_net_init(&cltsock->contex);
        gc_obj_hold(runtime->jvm->collector, cltarr);
        s32 ret = 0;
        while (1) {
            JBN_WORKER(runtime);
            jthread_block_enter(runtime);
            int accept_result=jarbox_net_accept_tcp(runtime->jvm->session,&ctx->fd,&cltsock->contex.fd);
            if(accept_result==-2) {
                JarBoxNetScope prior = jarbox_net_scope_enter(runtime->jvm->session, 0);
                ret = mbedtls_net_accept(ctx, &cltsock->contex, NULL, 0, NULL);
                jarbox_net_scope_leave(prior);
            } else {
                ret=accept_result==1?MBEDTLS_ERR_SSL_WANT_READ:accept_result;
            }
            jthread_block_exit(runtime);
            if (runtime->thrd_info->is_interrupt ||
                (runtime->jvm->session && __atomic_load_n(&runtime->jvm->session->network_stopping, __ATOMIC_ACQUIRE))) {
                ret = -1;
                break;
            }
            if (ret == MBEDTLS_ERR_SSL_WANT_READ) {
                if(accept_result==-2) {
                    thrd_yield();
                    mbedtls_net_usleep(10000);
                }
                continue;
            }
            if (ret < 0) ret = -1;
            break;
        }
        if (ret < 0) mbedtls_net_free(&cltsock->contex);
        gc_obj_release(runtime->jvm->collector, cltarr);
        push_ref(runtime->stack, ret < 0 ? NULL : cltarr);
    } else {
        push_ref(runtime->stack, NULL);
    }
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_accept0  \n");
#endif
    return 0;
}


static s32 jarbox_socket_connect(Runtime *runtime, s32 timeout_ms, int strict) {
    RuntimeStack *stack = runtime->stack;
    Instance *vmarr = localvar_getRefer(runtime->localvar, 0);
    Instance *host = localvar_getRefer(runtime->localvar, 1);
    Instance *port = localvar_getRefer(runtime->localvar, 2);
    s32 proto = localvar_getInt(runtime->localvar, 3);

    s32 ret = -1;
    if (jarbox_net_byte_array(vmarr, sizeof(VmSock)) &&
        jarbox_net_c_string(host, 2, sizeof(((VmSock *)0)->hostname)) &&
        jarbox_net_c_string(port, 2, sizeof(((VmSock *)0)->hostport))) {
        VmSock *vmsock = (VmSock *) vmarr->arr_body;
        mbedtls_net_context *ctx = &vmsock->contex;
        if (!jarbox_net_open_begin(&ctx->fd)) { push_int(stack, -1); return 0; }
        mbedtls_net_context candidate;mbedtls_net_init(&candidate);

        s32 hostlen = host->arr_length;
        if (hostlen > sizeof(vmsock->hostname)) {
            hostlen = sizeof(vmsock->hostname);
        }
        memcpy(&vmsock->hostname, host->arr_body, hostlen);//copy with 0
        memcpy(&vmsock->hostport, port->arr_body, port->arr_length);
        JBN_WORKER(runtime);
        jthread_block_enter(runtime);
        JarBoxNetScope prior = jarbox_net_scope_enter(runtime->jvm->session, timeout_ms);
        jarbox_net_scope_opening(&ctx->fd);
        ret = mbedtls_net_connect(&candidate, host->arr_body, port->arr_body, proto);
        int saved_errno=errno;
        if (!jarbox_net_open_finish(runtime->jvm->session,&ctx->fd,&candidate.fd,ret==0)) {
            if(ret==0){ret=-1;saved_errno=ECANCELED;}
            mbedtls_net_free(&candidate);
        }
        jarbox_net_scope_leave(prior);
        errno=saved_errno;
        if (runtime->jvm->session) {
            jbh_connect(&runtime->jvm->session->treo_state.game_health,ret);
#if __JVM_OS_IOS__
            if(ret && !runtime->thrd_info->is_stop && !runtime->thrd_info->is_interrupt)
                jbh_mark(&runtime->jvm->session->treo_state.game_health.connect_failure,
                    clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)/1000000,ret);
#endif
        }
#if defined(__APPLE__)
        const int connect_errno = ret == 0 ? 0 : errno;
#endif
#if defined(__APPLE__) || defined(__linux__)
        // Same low-latency default on iOS and the real desktop lab.
        // Configure low-latency mode before returning to Java. The leased
        // descriptor cannot be recycled while setsockopt is running.
        if(ret==0 && proto==MBEDTLS_NET_PROTO_TCP) {
            JarBoxNetLease lease;
            if(jarbox_net_acquire(runtime->jvm->session,&ctx->fd,&lease)) {
                int enabled=1;
                int result=setsockopt(lease.fd,IPPROTO_TCP,TCP_NODELAY,&enabled,sizeof(enabled));
                jarbox_net_ping_mark(runtime->jvm->session,&lease);
                jarbox_net_release(&lease);
#if defined(__APPLE__)
                fprintf(stderr,"[J2ME NET] TCP_NODELAY %s\n",result==0?"enabled":"not applied");
#else
                (void)result;
#endif
            }
        }
#endif
        jthread_block_exit(runtime);
#if defined(__APPLE__)
        // Capture the actual TCP attempt, not a speculative ClassLoader or
        // symbolic-method lookup. No destination hostname is recorded.
        if (proto == MBEDTLS_NET_PROTO_TCP) {
            char event[160];
            snprintf(event, sizeof(event),
                     "tcp_connect:%s,code=%d,errno=%d,port=%s",
                     ret == 0 ? "ok" : "failed", ret, connect_errno,
                     (const char *)port->arr_body);
            jvm_bridge_note_net_trace(event);
        }
#endif

#if _JVM_DEBUG_LOG_LEVEL > 5
        invoke_deepth(runtime);
        jvm_printf("org_mini_net_SocketNative_open0  \n");
#endif
    }
    push_int(stack, strict && ret == MBEDTLS_ERR_SSL_TIMEOUT ? -2 : ret < 0 ? -1 : 0);
    return 0;
}

s32 org_mini_net_SocketNative_connect0(Runtime *runtime, JClass *clazz) {
    return jarbox_socket_connect(runtime, 0, 0);
}
static s32 jarbox_java_socket_connect_timeout(Runtime *runtime, JClass *clazz) {
    return jarbox_socket_connect(runtime, localvar_getInt(runtime->localvar, 4), 1);
}
static s32 jarbox_java_socket_shutdown(Runtime *runtime, JClass *clazz) {
    Instance *a = localvar_getRefer(runtime->localvar, 0);
    int direction = localvar_getInt(runtime->localvar, 1);
    int ret = -1;
    if (jarbox_net_byte_array(a,sizeof(VmSock)) &&
        (direction == 0 || direction == 1)) {
        VmSock *sock = (VmSock *)a->arr_body;
        ret = jarbox_net_shutdown_fd(&sock->contex.fd, direction);
    }
    push_int(runtime->stack, ret);
    return 0;
}

/**
 * non_block and block socket both not block
 * if vm notify destroy then terminate read and return -1
 * if receive timeout is set, then timeout return -2
 * if error return -1
 * if receive bytes return len
 *
 * @param vmsock
 * @param buf
 * @param count
 * @param runtime
 * @return
 */
static s32 sock_recv_raw(VmSock *vmsock, mbedtls_net_context *transport, u8 *buf, s32 count, Runtime *runtime, int strict) {
    if (count == 0) return 0;
    if (count < 0) return -1;
    const s32 scoped_timeout = jarbox_net_http_read_ms();
    const s32 timeout = scoped_timeout > 0 ? scoped_timeout : __atomic_load_n(&vmsock->rcv_time_out,__ATOMIC_RELAXED);
    if (jarbox_net_http_status()) return -1;
    const s64 started = timeout > 0 ? nanoTime() : 0;
    // Poll in bounded slices so cancellation remains responsive even with
    // a long Java receive timeout. EINTR/WANT_READ never means a NUL byte.
    s32 remaining = timeout;
    while (!runtime->thrd_info->is_interrupt &&
           !(runtime->jvm->session && __atomic_load_n(&runtime->jvm->session->network_stopping,__ATOMIC_ACQUIRE))) {
        s32 ret;
        if (__atomic_load_n(&vmsock->non_block,__ATOMIC_RELAXED)) {
            ret = jarbox_net_recv_now(transport, buf, count);
        } else {
            s32 wait = 100;
            if (timeout > 0) {
                const s64 elapsed = (nanoTime() - started) / 1000000;
                if (elapsed >= timeout || remaining <= 0) return -2;
                if (elapsed >= 0 && timeout - elapsed < remaining)
                    remaining = (s32)(timeout - elapsed);
                if (remaining < wait) wait = remaining;
            }
            ret = mbedtls_net_recv_timeout(transport, buf, count, wait);
            if (ret == MBEDTLS_ERR_SSL_TIMEOUT && timeout > 0)
                remaining -= wait;
        }
        // Bytes already consumed from TCP must be reported to Java.
        // Cancellation cannot undo kernel progress without losing framing.
        if (ret<=0 && runtime->thrd_info->is_interrupt) return strict ? -3 : -1;
        if (ret == MBEDTLS_ERR_SSL_TIMEOUT) {
            if (__atomic_load_n(&vmsock->non_block,__ATOMIC_RELAXED)) return -2;
            if (timeout > 0 && remaining <= 0) return -2;
#if defined(TREO_ENERGY_QOS) && TREO_ENERGY_QOS && __JVM_OS_IOS__
            // The native receive loop already wakes in bounded slices.
            // A silent socket must not defer QoS until the next packet.
            jvm_bridge_energy_checkpoint(runtime->jvm->session);
#endif
            continue;
        }
        if (ret == MBEDTLS_ERR_SSL_WANT_READ) {
            if (__atomic_load_n(&vmsock->non_block,__ATOMIC_RELAXED)) return 0;
#if !defined(__APPLE__) && !defined(__linux__)
            thrd_yield();
#endif
            continue;
        }
        if (runtime->jvm->session) jbh_io(&runtime->jvm->session->treo_state.game_health,1,ret>0?ret:-1);
        return ret > 0 ? ret : ret == 0 ? -1 : strict ? -3 : -1; // EOF differs from I/O failure
    }
    return strict ? -3 : -1;
}

static s32 sock_recv_impl(VmSock *vmsock, u8 *buf, s32 count, Runtime *runtime, int strict) {
#if __JVM_OS_IOS__
    const int measure=count>0 && !__atomic_load_n(&vmsock->non_block,__ATOMIC_RELAXED) && runtime->jvm->session;
    const uint64_t start=measure?clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)/1000000:0;
#endif
    if(count<=0)return count==0?0:-1;
    JarBoxNetLease lease;
    if(!jarbox_net_acquire(runtime->jvm->session,&vmsock->contex.fd,&lease))
        return strict?-3:-1;
    mbedtls_net_context transport={0};transport.fd=lease.fd;
    s32 result=sock_recv_raw(vmsock,&transport,buf,count,runtime,strict);
#if __JVM_OS_IOS__
    const s32 raw_result=result;
#endif
    // The HTTP timeout must target this leased fd, not a handle that
    // another thread may already have closed or reconnected.
    if(!strict && result==-2 && jarbox_net_http_fail(2,&transport.fd))result=-1;
    jarbox_net_release(&lease);
#if __JVM_OS_IOS__
    if(measure && !runtime->thrd_info->is_stop && !runtime->thrd_info->is_interrupt) {
        JarBoxGameHealth *h=&runtime->jvm->session->treo_state.game_health;
        const uint64_t end=clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)/1000000;
        if(raw_result==-2)jbh_mark(&h->rx_timeout,end,raw_result);
        else if(raw_result<0)jbh_mark(&h->rx_terminal,end,raw_result);
        if(end>=start && end-start>=1000)
            jbh_mark(&h->rx_wait_long,end,(int)(end-start>32767?32767:end-start));
    }
#endif
    return result;
}
/* Time from completed receive to VM unblocking/safepoint return.
 * Does not measure Wi-Fi RTT or subsequent Java message dispatch. */
static inline void jarbox_rx_block_exit(Runtime *runtime,int result) {
    uint64_t start=result>0 && runtime->jvm->session?jbh_now_ns():0;
    jthread_block_exit(runtime);
    if(start && !runtime->thrd_info->is_stop) {
        uint64_t end=jbh_now_ns();
        JarBoxGameHealth *h=&runtime->jvm->session->treo_state.game_health;
        jbh_latency(&h->rx_resume_latency,end,start);
        jbh_delay(&h->rx_resume_ms,end,start);
    }
}
static s32 sock_recv(VmSock *vmsock, u8 *buf, s32 count, Runtime *runtime) {
    return sock_recv_impl(vmsock, buf, count, runtime, 0);
}

static s32 sock_send_raw(VmSock *vmsock, mbedtls_net_context *transport, const u8 *buf, s32 count, Runtime *runtime) {
    if (count == 0) return 0;
    if (count < 0 || jarbox_net_http_status()) return -1;
    while (!runtime->thrd_info->is_interrupt &&
           !(runtime->jvm->session && __atomic_load_n(&runtime->jvm->session->network_stopping,__ATOMIC_ACQUIRE))) {
        s32 ret = jarbox_net_send_slice(transport, buf, count, __atomic_load_n(&vmsock->non_block,__ATOMIC_RELAXED)?0:100);
        if (ret == MBEDTLS_ERR_SSL_WANT_WRITE) {
            if (__atomic_load_n(&vmsock->non_block,__ATOMIC_RELAXED)) return 0;
#if !defined(__APPLE__) && !defined(__linux__)
            thrd_yield();
#endif
            continue;
        }
        // Preserve actual partial counts for native callers that loop.
        if (runtime->jvm->session) {
            jbh_io(&runtime->jvm->session->treo_state.game_health,0,ret);
#if __JVM_OS_IOS__
            if(ret<=0 && !runtime->thrd_info->is_stop && !runtime->thrd_info->is_interrupt)
                jbh_mark(&runtime->jvm->session->treo_state.game_health.tx_terminal,
                    clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)/1000000,ret);
#endif
        }
        return ret > 0 ? ret : -1;
    }
    return -1;
}

static s32 sock_send(VmSock *vmsock, const u8 *buf, s32 count, Runtime *runtime) {
    if(count<=0)return count==0?0:-1;
    uint64_t started=runtime->jvm->session?jbh_now_ns():0;
    JarBoxNetLease lease;
    if(!jarbox_net_acquire(runtime->jvm->session,&vmsock->contex.fd,&lease))return -1;
    mbedtls_net_context transport={0};transport.fd=lease.fd;
    s32 result=sock_send_raw(vmsock,&transport,buf,count,runtime);
    jarbox_net_release(&lease);
    if(started && result>0)
        jbh_latency(&runtime->jvm->session->treo_state.game_health.tx_native_latency,jbh_now_ns(),started);
    return result;
}
static int jarbox_socket_range_valid(s32 capacity, s32 offset, s32 count) {
    return capacity >= 0 && offset >= 0 && count >= 0 &&
           offset <= capacity && count <= capacity - offset;
}

static s32 jarbox_socket_byte_result(s32 result, u8 byte) {
    // Native nonblocking buffer reads can return 0 (would block).
    // A one-byte Java read cannot: zero is a valid received byte.
    return result > 0 ? (s32)byte : result == 0 ? -2 : result;
}

s32 org_mini_net_SocketNative_readBuf(Runtime *runtime, JClass *clazz) {
    Instance *vmarr = localvar_getRefer(runtime->localvar, 0);
    Instance *jbyte_arr = localvar_getRefer(runtime->localvar, 1);
    s32 offset = localvar_getInt(runtime->localvar, 2);
    s32 count = localvar_getInt(runtime->localvar, 3);
    s32 ret = -1;
    if (jarbox_net_byte_array(vmarr,sizeof(VmSock)) && jarbox_net_byte_array(jbyte_arr,0) &&
        jarbox_socket_range_valid(jbyte_arr->arr_length, offset, count)) {
        VmSock *vmsock = (VmSock *) vmarr->arr_body;

#if defined(__APPLE__)
        int first_read = jarbox_socket_note_read_begin(vmsock, count, 0);
#endif
        if(count>0) JBN_WORKER(runtime);
        jthread_block_enter(runtime);
        ret = sock_recv(vmsock, (u8 *) jbyte_arr->arr_body + offset, count, runtime);
#if defined(__APPLE__)
        jarbox_socket_note_read_return(first_read, ret);
#endif
        jarbox_rx_block_exit(runtime,ret);
#if defined(__APPLE__)
        jarbox_socket_note_io(vmsock, 1, count, ret, 0);
#endif
    }
    push_int(runtime->stack, ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_readBuf  \n");
#endif
    return 0;
}

s32 org_mini_net_SocketNative_readByte(Runtime *runtime, JClass *clazz) {
    Instance *vmarr = localvar_getRefer(runtime->localvar, 0);
    s32 ret = -1;
    u8 b = 0;
    if (jarbox_net_byte_array(vmarr,sizeof(VmSock))) {
        VmSock *vmsock = (VmSock *) vmarr->arr_body;
#if defined(__APPLE__)
        int first_read = jarbox_socket_note_read_begin(vmsock, 1, 1);
#endif
        JBN_WORKER(runtime);
        jthread_block_enter(runtime);
        ret = sock_recv(vmsock, &b, 1, runtime);
#if defined(__APPLE__)
        jarbox_socket_note_read_return(first_read, ret);
#endif
        jarbox_rx_block_exit(runtime,ret);
#if defined(__APPLE__)
        jarbox_socket_note_io(vmsock, 1, 1, ret, 1);
#endif
    }
    push_int(runtime->stack, jarbox_socket_byte_result(ret, b));

#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_readByte  \n");
#endif
    return 0;
}


s32 org_mini_net_SocketNative_writeBuf(Runtime *runtime, JClass *clazz) {
    Instance *vmarr = localvar_getRefer(runtime->localvar, 0);
    Instance *jbyte_arr = (Instance *) localvar_getRefer(runtime->localvar, 1);
    s32 offset = localvar_getInt(runtime->localvar, 2);
    s32 count = localvar_getInt(runtime->localvar, 3);
    s32 ret = -1;
    if (jarbox_net_byte_array(vmarr,sizeof(VmSock)) && jarbox_net_byte_array(jbyte_arr,0) &&
        jarbox_socket_range_valid(jbyte_arr->arr_length, offset, count)) {
        VmSock *vmsock = (VmSock *) vmarr->arr_body;
        if(count>0) JBN_WORKER(runtime);
        jthread_block_enter(runtime);
        ret = sock_send(vmsock, (const u8 *) jbyte_arr->arr_body + offset, count, runtime);
        jthread_block_exit(runtime);
#if defined(__APPLE__)
        jarbox_socket_note_io(vmsock, 0, count, ret, 0);
#endif
    }
    push_int(runtime->stack, ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_writeBuf  \n");
#endif
    return 0;
}

s32 org_mini_net_SocketNative_writeByte(Runtime *runtime, JClass *clazz) {
    Instance *vmarr = localvar_getRefer(runtime->localvar, 0);
    s32 val = localvar_getInt(runtime->localvar, 1);
    u8 b = (u8) val;
    s32 ret = -1;
    if (jarbox_net_byte_array(vmarr,sizeof(VmSock))) {
        VmSock *vmsock = (VmSock *) vmarr->arr_body;
        JBN_WORKER(runtime);
        jthread_block_enter(runtime);
        ret = sock_send(vmsock, &b, 1, runtime);
        jthread_block_exit(runtime);
#if defined(__APPLE__)
        jarbox_socket_note_io(vmsock, 0, 1, ret, 1);
#endif
    }
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_writeByte  \n");
#endif
    push_int(runtime->stack, ret);
    return 0;
}

// Java Socket InputStream uses a strict result contract. GCF's older native
// interface keeps its historical result codes for compatibility.
static s32 jarbox_java_socket_read_stream(Runtime *runtime, JClass *clazz) {
    Instance *handle = localvar_getRefer(runtime->localvar, 0);
    Instance *data = localvar_getRefer(runtime->localvar, 1);
    s32 off = localvar_getInt(runtime->localvar, 2);
    s32 count = localvar_getInt(runtime->localvar, 3);
    s32 result = -3;
    if (jarbox_net_byte_array(handle,sizeof(VmSock)) && jarbox_net_byte_array(data,0) &&
        jarbox_socket_range_valid(data->arr_length, off, count)) {
        VmSock *sock = (VmSock *)handle->arr_body;
#if defined(__APPLE__)
        int first_read = jarbox_socket_note_read_begin(sock, count, 0);
#endif
        if(count>0) JBN_WORKER(runtime);
        jthread_block_enter(runtime);
        result = sock_recv_impl(sock, (u8 *)data->arr_body + off, count, runtime, 1);
#if defined(__APPLE__)
        jarbox_socket_note_read_return(first_read, result);
#endif
        jarbox_rx_block_exit(runtime,result);
#if defined(__APPLE__)
        jarbox_socket_note_io(sock, 1, count, result, 0);
#endif
        if (count > 0 && result == 0) result = -2;
    }
    push_int(runtime->stack, result);
    return 0;
}

/* Scalar read uses native stack storage, preserving strict stream results. */
static s32 jarbox_java_socket_read_byte(Runtime *runtime, JClass *clazz) {
    Instance *handle=localvar_getRefer(runtime->localvar,0);
    s32 result=-3;
    u8 byte=0;
    if(jarbox_net_byte_array(handle,sizeof(VmSock))) {
        VmSock *sock=(VmSock *)handle->arr_body;
#if defined(__APPLE__)
        int first_read=jarbox_socket_note_read_begin(sock,1,1);
#endif
        JBN_WORKER(runtime);
        jthread_block_enter(runtime);
        result=sock_recv_impl(sock,&byte,1,runtime,1);
#if defined(__APPLE__)
        jarbox_socket_note_read_return(first_read,result);
#endif
        jarbox_rx_block_exit(runtime,result);
#if defined(__APPLE__)
        jarbox_socket_note_io(sock,1,1,result,1);
#endif
        result=jarbox_socket_byte_result(result,byte);
    }
    push_int(runtime->stack,result);
    return 0;
}
s32 org_mini_net_SocketNative_available0(Runtime *runtime, JClass *clazz) {
    // java.net.SocketInputStream.available() must report bytes already queued
    // by the OS. Returning 0 unconditionally hides server replies from
    // MIDlets which use available() before consuming initial server lists.
    Instance *vmarr = localvar_getRefer(runtime->localvar, 0);
    s32 available = 0;
    if (jarbox_net_byte_array(vmarr,sizeof(VmSock))) {
        VmSock *sock = (VmSock *)vmarr->arr_body;
        JarBoxNetLease lease;
        if(jarbox_net_acquire(runtime->jvm->session,&sock->contex.fd,&lease)) {
            JBN_WORKER(runtime);
            available = jarbox_socket_bytes_available(lease.fd);
            jarbox_net_release(&lease);
        }
#if defined(__APPLE__)
        if (available > 0 &&
            !__atomic_exchange_n(&sock->net_available_once, 1, __ATOMIC_RELAXED)) {
            // One metadata event per socket, never a payload or URL.
            jvm_bridge_note_net_trace("tcp_first_available:has_pending_bytes");
        }
#endif
    }
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_available0  \n");
#endif
    push_int(runtime->stack, available);
    return 0;
}

s32 org_mini_net_SocketNative_close0(Runtime *runtime, JClass *clazz) {
    Instance *vmarr = localvar_getRefer(runtime->localvar, 0);
    if (!jarbox_net_byte_array(vmarr,sizeof(VmSock))) return 0;
    VmSock *vmsock = (VmSock *) vmarr->arr_body;
    mbedtls_net_context *ctx = &vmsock->contex;
#if defined(__APPLE__)
    char event[120];
    snprintf(event, sizeof(event),
             "tcp_close:sent=%u,received=%u,send_error=%u,read_error=%u",
             (unsigned)vmsock->net_sent_once, (unsigned)vmsock->net_read_once,
             (unsigned)vmsock->net_send_error_once, (unsigned)vmsock->net_read_error_once);
    jvm_bridge_note_net_trace(event);
    if (vmsock->hostport[0] == '2' && strcmp(vmsock->hostport, "2024") == 0) {
        snprintf(event, sizeof(event), "tcp_prelude_totals:tx=%llu,rx=%llu,short_writes=%llu",
                 (unsigned long long)__atomic_load_n(&vmsock->net_tx_bytes, __ATOMIC_RELAXED),
                 (unsigned long long)__atomic_load_n(&vmsock->net_rx_bytes, __ATOMIC_RELAXED),
                 (unsigned long long)__atomic_load_n(&vmsock->net_short_writes, __ATOMIC_RELAXED));
        jvm_bridge_note_net_trace(event);
    }
#endif
    jthread_block_enter(runtime);
    jarbox_net_close_handle(&ctx->fd);
    jthread_block_exit(runtime);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_close0  \n");
#endif
    return 0;
}

s32 org_mini_net_SocketNative_setOption0(Runtime *runtime, JClass *clazz) {
    Instance *vmarr = localvar_getRefer(runtime->localvar, 0);
    s32 type = localvar_getInt(runtime->localvar, 1);
    s32 val = localvar_getInt(runtime->localvar, 2);
    s32 val2 = localvar_getInt(runtime->localvar, 3);
    s32 ret = -1;
    if (jarbox_net_byte_array(vmarr, sizeof(VmSock))) {
        VmSock *sock=(VmSock *)vmarr->arr_body;
        JarBoxNetLease lease;
        if(jarbox_net_acquire(runtime->jvm->session,&sock->contex.fd,&lease)) {
            // Use the pinned descriptor, not the concurrently invalidated handle.
            VmSock local={0};local.contex.fd=lease.fd;
            ret=sock_option(&local,type,val,val2);
            if(ret==0) {
                if(type==SOCK_OP_TYPE_NON_BLOCK)__atomic_store_n(&sock->non_block,local.non_block,__ATOMIC_RELAXED);
                if(type==SOCK_OP_TYPE_TIMEOUT)__atomic_store_n(&sock->rcv_time_out,local.rcv_time_out,__ATOMIC_RELAXED);
                if(type==SOCK_OP_TYPE_REUSEADDR)__atomic_store_n(&sock->reuseaddr,local.reuseaddr,__ATOMIC_RELAXED);
            }
            jarbox_net_release(&lease);
        }
    }
    push_int(runtime->stack, ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_setOption0  \n");
#endif
    return 0;
}


s32 org_mini_net_SocketNative_getOption0(Runtime *runtime, JClass *clazz) {
    Instance *vmarr = localvar_getRefer(runtime->localvar, 0);
    s32 type = localvar_getInt(runtime->localvar, 1);

    s32 ret = -1;
    if (jarbox_net_byte_array(vmarr, sizeof(VmSock))) {
        VmSock *sock=(VmSock *)vmarr->arr_body;
        JarBoxNetLease lease;
        if(jarbox_net_acquire(runtime->jvm->session,&sock->contex.fd,&lease)) {
            VmSock local={0};local.contex.fd=lease.fd;
            local.non_block=__atomic_load_n(&sock->non_block,__ATOMIC_RELAXED);
            ret=sock_get_option(&local,type);
            jarbox_net_release(&lease);
        }
    }
    push_int(runtime->stack, ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_getOption0  \n");
#endif
    return 0;
}


s32 org_mini_net_SocketNative_getSockAddr(Runtime *runtime, JClass *clazz) {
    Instance *vmarr = localvar_getRefer(runtime->localvar, 0);
    s32 mode = localvar_getInt(runtime->localvar, 1);
    Instance *result = NULL;
    if (jarbox_net_byte_array(vmarr,sizeof(VmSock)) && (mode == 0 || mode == 1)) {
        VmSock *sock = (VmSock *)vmarr->arr_body;
        struct sockaddr_storage addr = {0};
        socklen_t size = sizeof(addr);
        int status=-1;
        JarBoxNetLease lease;
        if(jarbox_net_acquire(runtime->jvm->session,&sock->contex.fd,&lease)) {
            status=mode==0?getpeername(lease.fd,(struct sockaddr *)&addr,&size)
                          :getsockname(lease.fd,(struct sockaddr *)&addr,&size);
            jarbox_net_release(&lease);
        }
        if (status == 0) {
            char ip[INET6_ADDRSTRLEN];
            int port = 0;
            const char *name = NULL;
            if (addr.ss_family == AF_INET && size >= sizeof(struct sockaddr_in)) {
                const struct sockaddr_in *a = (const struct sockaddr_in *)&addr;
                port = ntohs(a->sin_port);
                name = inet_ntop(AF_INET, &a->sin_addr, ip, sizeof(ip));
            } else if (addr.ss_family == AF_INET6 && size >= sizeof(struct sockaddr_in6)) {
                const struct sockaddr_in6 *a = (const struct sockaddr_in6 *)&addr;
                port = ntohs(a->sin6_port);
                name = inet_ntop(AF_INET6, &a->sin6_addr, ip, sizeof(ip));
            }
            if (name) {
                Utf8String *str = utf8_create();
                utf8_append_c(str, ip);
                utf8_append_c(str, ":");
                utf8_append_s64(str, port, 10);
                result = jstring_create(str, runtime);
                utf8_destroy(str);
            }
        }
    }
    push_ref(runtime->stack, result);
    return 0;
}

s32 org_mini_net_SocketNative_host2ip(Runtime *runtime, JClass *clazz) {
    Instance *host = (Instance *) localvar_getRefer(runtime->localvar, 0);

    Instance *jbyte_arr = NULL;
    if (jarbox_net_c_string(host, 2, 1024)) {

        c8 buf[50] = {0};
        jthread_block_enter(runtime);
        s32 ret = host_2_ip(host->arr_body, buf, sizeof(buf));
        jthread_block_exit(runtime);
        if (ret >= 0) {
            s32 buflen = strlen(buf);
            jbyte_arr = jarray_create_by_type_index(runtime, buflen, DATATYPE_BYTE);
            if (jbyte_arr && buflen) memmove(jbyte_arr->arr_body, buf, buflen);
        }
    }
    push_ref(runtime->stack, jbyte_arr);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_host2ip4  \n");
#endif
    return 0;
}

s32 org_mini_net_SocketNative_sslc_construct_entry(Runtime *runtime, JClass *clazz) {
    Instance *jbyte_arr = jarray_create_by_type_index(runtime, sizeof(struct _SSLC_Entry), DATATYPE_BYTE);
    if (jbyte_arr) mbedtls_net_init(&((SSLC_Entry *)jbyte_arr->arr_body)->server_fd);
    push_ref(runtime->stack, jbyte_arr);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_sslc_construct_entry  \n");
#endif
    return 0;
}

s32 org_mini_net_SocketNative_sslc_init(Runtime *runtime, JClass *clazz) {
    s32 v = -1;
    Instance *jbyte_arr = (Instance *) localvar_getRefer(runtime->localvar, 0);
    if (jarbox_net_byte_array(jbyte_arr,sizeof(SSLC_Entry))) {
        v = sslc_init((SSLC_Entry *) jbyte_arr->arr_body);
    }
    push_int(runtime->stack, v);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_sslc_init  \n");
#endif
    return 0;
}

s32 org_mini_net_SocketNative_sslc_wrap(Runtime *runtime, JClass *clazz) {
    s32 ret = -1;
    Instance *jbyte_arr = (Instance *) localvar_getRefer(runtime->localvar, 0);
    Instance *conn_arr = (Instance *) localvar_getRefer(runtime->localvar, 1);
    Instance *host_arr = (Instance *) localvar_getRefer(runtime->localvar, 2);
    if (jarbox_net_byte_array(jbyte_arr,sizeof(SSLC_Entry)) &&
        jarbox_net_byte_array(conn_arr,sizeof(VmSock)) &&
        jarbox_net_c_string(host_arr,2,1024)) {
        VmSock *vmsock = (VmSock *) conn_arr->arr_body;
        JarBoxNetLease lease;
        JBN_WORKER(runtime);
        jthread_block_enter(runtime);
        if(jarbox_net_acquire(runtime->jvm->session,&vmsock->contex.fd,&lease)) {
            JarBoxNetScope prior=jarbox_net_scope_enter(runtime->jvm->session,0);
            ret=sslc_wrap((SSLC_Entry *)jbyte_arr->arr_body,lease.fd,host_arr->arr_body);
            if(ret<0)sslc_close((SSLC_Entry *)jbyte_arr->arr_body);
            jarbox_net_scope_leave(prior);
            jarbox_net_release(&lease);
        }
        jthread_block_exit(runtime);
    }
    push_int(runtime->stack, ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_http_open  \n");
#endif
    return 0;
}

s32 org_mini_net_SocketNative_sslc_connect(Runtime *runtime, JClass *clazz) {
    s32 ret = -1;
    Instance *jbyte_arr = (Instance *) localvar_getRefer(runtime->localvar, 0);
    Instance *host_arr = (Instance *) localvar_getRefer(runtime->localvar, 1);
    Instance *port_arr = (Instance *) localvar_getRefer(runtime->localvar, 2);
    if (jarbox_net_byte_array(jbyte_arr,sizeof(SSLC_Entry)) &&
        jarbox_net_c_string(host_arr,2,1024) && jarbox_net_c_string(port_arr,2,6)) {
        JarBoxNetScope prior = jarbox_net_scope_enter(runtime->jvm->session, 0);
        JBN_WORKER(runtime);
        jthread_block_enter(runtime);
        ret = sslc_connect((SSLC_Entry *) jbyte_arr->arr_body, host_arr->arr_body, port_arr->arr_body);
        if (ret < 0) sslc_close((SSLC_Entry *)jbyte_arr->arr_body);
        jthread_block_exit(runtime);
        jarbox_net_scope_leave(prior);
    }
    push_int(runtime->stack, ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_http_open  \n");
#endif
    return 0;
}

s32 org_mini_net_SocketNative_sslc_close(Runtime *runtime, JClass *clazz) {
    s32 ret = -1;
    Instance *jbyte_arr = (Instance *) localvar_getRefer(runtime->localvar, 0);
    if (jarbox_net_byte_array(jbyte_arr,sizeof(SSLC_Entry))) {
        jthread_block_enter(runtime);
        ret = sslc_close((SSLC_Entry *) jbyte_arr->arr_body);
        jthread_block_exit(runtime);
    }
    push_int(runtime->stack, ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_http_close  \n");
#endif
    return 0;
}

s32 org_mini_net_SocketNative_sslc_read(Runtime *runtime, JClass *clazz) {
    s32 ret = -1;
    Instance *jbyte_arr = (Instance *) localvar_getRefer(runtime->localvar, 0);
    Instance *data_arr = (Instance *) localvar_getRefer(runtime->localvar, 1);
    s32 offset = localvar_getInt(runtime->localvar, 2);
    s32 len = localvar_getInt(runtime->localvar, 3);
    if (jarbox_net_byte_array(jbyte_arr,sizeof(SSLC_Entry)) && jarbox_net_byte_array(data_arr,0) &&
        jarbox_socket_range_valid(data_arr->arr_length, offset, len)) {
        if (len == 0) { push_int(runtime->stack, 0); return 0; }
        JBN_WORKER(runtime);
        jthread_block_enter(runtime);
        ret = sslc_read((SSLC_Entry *) jbyte_arr->arr_body, data_arr->arr_body + offset, len);
        jarbox_rx_block_exit(runtime,ret);
        if (runtime->jvm->session) jbh_io(&runtime->jvm->session->treo_state.game_health,1,ret>0?ret:-1);
    }
    push_int(runtime->stack, ret < 0 ? -1 : ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_http_init  \n");
#endif
    return 0;
}

s32 org_mini_net_SocketNative_sslc_write(Runtime *runtime, JClass *clazz) {
    s32 ret = -1;
    Instance *jbyte_arr = (Instance *) localvar_getRefer(runtime->localvar, 0);
    Instance *data_arr = (Instance *) localvar_getRefer(runtime->localvar, 1);
    s32 offset = localvar_getInt(runtime->localvar, 2);
    s32 len = localvar_getInt(runtime->localvar, 3);
    if (jarbox_net_byte_array(jbyte_arr,sizeof(SSLC_Entry)) && jarbox_net_byte_array(data_arr,0) &&
        jarbox_socket_range_valid(data_arr->arr_length, offset, len)) {
        if (len == 0) { push_int(runtime->stack, 0); return 0; }
        JBN_WORKER(runtime);
        jthread_block_enter(runtime);
        ret = sslc_write((SSLC_Entry *) jbyte_arr->arr_body, data_arr->arr_body + offset, len);
        jthread_block_exit(runtime);
        if (runtime->jvm->session) jbh_io(&runtime->jvm->session->treo_state.game_health,0,ret);
    }
    push_int(runtime->stack, ret < 0 ? -1 : ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_net_SocketNative_http_close  \n");
#endif
    return 0;
}

//------------------------------------------------------------------------------------
//                              File
//------------------------------------------------------------------------------------

s32 isDir(Utf8String *path) {
    struct stat buf;
    return stat(utf8_cstr(path), &buf) == 0 && S_ISDIR(buf.st_mode);
}

extern Utf8String *os_get_tmp_dir();

extern s32 conv_platform_encoding_2_utf8(Utf8String *dst, const c8 *src);

extern s32 conv_utf8_2_platform_encoding(ByteBuf *dst, Utf8String *src);

#if __JVM_OS_IOS__
/* JARBOX_FILE_OWNER_BEGIN */
#include <pthread.h>
typedef struct JarBoxFile {
    uint64_t id;
    JarBoxSession *owner;
    FILE *stream;
    pthread_mutex_t io;
    unsigned refs;
    struct JarBoxFile *next;
} JarBoxFile;
static pthread_mutex_t jarbox_file_lock = PTHREAD_MUTEX_INITIALIZER;
static JarBoxFile *jarbox_files;
static uint64_t jarbox_file_serial;

// Unique opaque handles prevent stale FILE* reuse across closed streams.
static uint64_t jarbox_file_register(JarBoxSession *owner, FILE *stream) {
    if (!stream) return 0;
    JarBoxFile *f = owner ? calloc(1, sizeof(*f)) : NULL;
    if (!f || pthread_mutex_init(&f->io, NULL)) {
        free(f); fclose(stream); return 0;
    }
    f->owner = owner; f->stream = stream; f->refs = 1;
    pthread_mutex_lock(&jarbox_file_lock);
    if (jarbox_file_serial == INT64_MAX) {
        pthread_mutex_unlock(&jarbox_file_lock);
        pthread_mutex_destroy(&f->io); free(f); fclose(stream); return 0;
    }
    f->id = ++jarbox_file_serial;
    uint64_t id = f->id;
    f->next = jarbox_files; jarbox_files = f;
    pthread_mutex_unlock(&jarbox_file_lock);
    return id;
}
static void jarbox_file_unref(JarBoxFile *f) {
    pthread_mutex_lock(&jarbox_file_lock);
    int dead = --f->refs == 0;
    pthread_mutex_unlock(&jarbox_file_lock);
    if (dead) { pthread_mutex_destroy(&f->io); free(f); }
}
// Metadata lock never spans I/O. Only operations on the same stream serialize.
static JarBoxFile *jarbox_file_acquire(JarBoxSession *owner, uint64_t id) {
    pthread_mutex_lock(&jarbox_file_lock);
    JarBoxFile *f = jarbox_files;
    while (f && (f->id != id || f->owner != owner)) f = f->next;
    if (f) ++f->refs;
    pthread_mutex_unlock(&jarbox_file_lock);
    if (!f) return NULL;
    pthread_mutex_lock(&f->io);
    if (!f->stream) {
        pthread_mutex_unlock(&f->io); jarbox_file_unref(f); return NULL;
    }
    return f;
}
static void jarbox_file_put(JarBoxFile *f) {
    if (!f) return;
    pthread_mutex_unlock(&f->io);
    jarbox_file_unref(f);
}
static JarBoxFile *jarbox_file_detach(JarBoxSession *owner, uint64_t id, int any) {
    pthread_mutex_lock(&jarbox_file_lock);
    JarBoxFile **link = &jarbox_files;
    while (*link && ((*link)->owner != owner || (!any && (*link)->id != id)))
        link = &(*link)->next;
    JarBoxFile *f = *link;
    if (f) { *link = f->next; f->next = NULL; }
    pthread_mutex_unlock(&jarbox_file_lock);
    return f;
}
static int jarbox_file_dispose(JarBoxFile *f) {
    if (!f) return -1;
    pthread_mutex_lock(&f->io);
    FILE *stream = f->stream;
    f->stream = NULL;
    int result = stream ? fclose(stream) : -1;
    pthread_mutex_unlock(&f->io);
    jarbox_file_unref(f);
    return result;
}
static int jarbox_file_close(JarBoxSession *owner, uint64_t id) {
    return jarbox_file_dispose(jarbox_file_detach(owner, id, 0));
}
// Only after the native worker/callback and GC finalizer barriers.
unsigned jarbox_file_release_owner(JarBoxSession *owner) {
    unsigned count = 0;
    if (!owner) return 0;
    JarBoxFile *f;
    while ((f = jarbox_file_detach(owner, 0, 1)) != NULL) {
        jarbox_file_dispose(f); ++count;
    }
    return count;
}
/* JARBOX_FILE_OWNER_END */
#endif

s32 org_mini_fs_InnerFile_openFile(Runtime *runtime, JClass *clazz) {
    Instance *name_arr = localvar_getRefer(runtime->localvar, 0);
    Instance *mode_arr = localvar_getRefer(runtime->localvar, 1);
    if (name_arr && mode_arr) {
        Utf8String *filepath = utf8_create_c(name_arr->arr_body);
        ByteBuf *platformPath = bytebuf_create(0);
        conv_utf8_2_platform_encoding(platformPath, filepath);

        FILE *fd = fopen(platformPath->buf, mode_arr->arr_body);
#if __JVM_OS_IOS__
        push_long(runtime->stack, (s64)jarbox_file_register(runtime->jvm->session, fd));
#else
        push_long(runtime->stack, (s64) (intptr_t) fd);
#endif

        bytebuf_destroy(platformPath);
        utf8_destroy(filepath);
    } else {
        push_long(runtime->stack, 0);
    }

#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_openFile  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_openFD(Runtime *runtime, JClass *clazz) {
    s32 pfd = localvar_getInt(runtime->localvar, 0);
    Instance *mode_arr = localvar_getRefer(runtime->localvar, 1);
    if (pfd >= 0 && mode_arr) {
#if __JVM_OS_IOS__
        // Each stream owns its descriptor; never fclose process stdio or
        // a descriptor already managed by another stream.
        int copy = dup(pfd);
        FILE *fd = copy < 0 ? NULL : fdopen(copy, mode_arr->arr_body);
        if (!fd && copy >= 0) close(copy);
        push_long(runtime->stack, (s64)jarbox_file_register(runtime->jvm->session, fd));
#else
        FILE *fd = fdopen(pfd, mode_arr->arr_body);
        push_long(runtime->stack, (s64) (intptr_t) fd);
#endif
    } else {
        push_long(runtime->stack, 0);
    }

#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_openFD  \n");
#endif
    return 0;
}

extern s32 os_fileno(FILE *fd);

s32 org_mini_fs_InnerFile_fileno(Runtime *runtime, JClass *clazz) {
    Long2Double l2d;
    l2d.l = localvar_getLong(runtime->localvar, 0);
#if __JVM_OS_IOS__
    JarBoxFile *lease = jarbox_file_acquire(runtime->jvm->session, (uint64_t)l2d.l);
    FILE *fd = lease ? lease->stream : NULL;
#else
    FILE *fd = (FILE *) (intptr_t) l2d.l;
#endif
    push_int(runtime->stack, fd ? os_fileno(fd) : -1);

#if __JVM_OS_IOS__
    jarbox_file_put(lease);
#endif
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_openFile  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_closeFile(Runtime *runtime, JClass *clazz) {
    Long2Double l2d;
    l2d.l = localvar_getLong(runtime->localvar, 0);
#if __JVM_OS_IOS__
    s32 ret = jarbox_file_close(runtime->jvm->session, (uint64_t)l2d.l);
#else
    FILE *fd = (FILE *) (intptr_t) l2d.l;
    s32 ret = fd ? fclose(fd) : -1;
#endif
    push_int(runtime->stack, ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_closeFile  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_read0(Runtime *runtime, JClass *clazz) {
    Long2Double l2d;
    l2d.l = localvar_getLong(runtime->localvar, 0);
#if __JVM_OS_IOS__
    JarBoxFile *lease = jarbox_file_acquire(runtime->jvm->session, (uint64_t)l2d.l);
    FILE *fd = lease ? lease->stream : NULL;
#else
    FILE *fd = (FILE *) (intptr_t) l2d.l;
#endif
    s32 ret = -1;
    if (fd) {
        ret = fgetc(fd);
        if (ret == EOF) {
            push_int(runtime->stack, -1);
        } else {
            push_int(runtime->stack, ret);
        }
    } else {
        push_int(runtime->stack, ret);
    }

#if __JVM_OS_IOS__
    jarbox_file_put(lease);
#endif
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_read0  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_write0(Runtime *runtime, JClass *clazz) {
    Long2Double l2d;
    l2d.l = localvar_getLong(runtime->localvar, 0);
#if __JVM_OS_IOS__
    JarBoxFile *lease = jarbox_file_acquire(runtime->jvm->session, (uint64_t)l2d.l);
    FILE *fd = lease ? lease->stream : NULL;
#else
    FILE *fd = (FILE *) (intptr_t) l2d.l;
#endif
    u8 byte = (u8) localvar_getInt(runtime->localvar, 2);
    s32 ret = -1;
    if (fd) {
        ret = fputc(byte, fd);
        if (ret == EOF) {
            push_int(runtime->stack, -1);
        } else {
            push_int(runtime->stack, byte);
        }
    } else {
        push_int(runtime->stack, ret);
    }

#if __JVM_OS_IOS__
    jarbox_file_put(lease);
#endif
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_write0  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_readbuf(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Long2Double l2d;
    l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
#if __JVM_OS_IOS__
    JarBoxFile *lease = jarbox_file_acquire(runtime->jvm->session, (uint64_t)l2d.l);
    FILE *fd = lease ? lease->stream : NULL;
#else
    FILE *fd = (FILE *) (intptr_t) l2d.l;
#endif
    Instance *bytes_arr = localvar_getRefer(runtime->localvar, pos++);
    s32 offset = localvar_getInt(runtime->localvar, pos++);
    s32 len = localvar_getInt(runtime->localvar, pos++);
    s32 ret = -1;
    if (fd && bytes_arr && jarbox_socket_range_valid(bytes_arr->arr_length, offset, len)) {
        ret = (s32) fread(bytes_arr->arr_body + offset, 1, len, fd);
    }
    if (ret == 0) {
        ret = -1;
    }
    push_int(runtime->stack, ret);

#if __JVM_OS_IOS__
    jarbox_file_put(lease);
#endif
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_readbuf  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_writebuf(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Long2Double l2d;
    l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
#if __JVM_OS_IOS__
    JarBoxFile *lease = jarbox_file_acquire(runtime->jvm->session, (uint64_t)l2d.l);
    FILE *fd = lease ? lease->stream : NULL;
#else
    FILE *fd = (FILE *) (intptr_t) l2d.l;
#endif
    Instance *bytes_arr = localvar_getRefer(runtime->localvar, pos++);
    s32 offset = localvar_getInt(runtime->localvar, pos++);
    s32 len = localvar_getInt(runtime->localvar, pos++);
    s32 ret = -1;
    if (fd && bytes_arr && jarbox_socket_range_valid(bytes_arr->arr_length, offset, len)) {
        ret = (s32) fwrite(bytes_arr->arr_body + offset, 1, len, fd);
        if (ret == 0) {
            ret = -1;
        }
        push_int(runtime->stack, ret);
    } else {
        push_int(runtime->stack, ret);
    }

#if __JVM_OS_IOS__
    jarbox_file_put(lease);
#endif
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_writebuf  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_seek0(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Long2Double l2d;
    l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
#if __JVM_OS_IOS__
    JarBoxFile *lease = jarbox_file_acquire(runtime->jvm->session, (uint64_t)l2d.l);
    FILE *fd = lease ? lease->stream : NULL;
#else
    FILE *fd = (FILE *) (intptr_t) l2d.l;
#endif
    l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s64 filepos = l2d.l;
    s32 ret = -1;
    if (fd) {
        ret = fseek(fd, (long) filepos, SEEK_SET);
    }
    push_int(runtime->stack, ret);
#if __JVM_OS_IOS__
    jarbox_file_put(lease);
#endif
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_seek0  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_available0(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Long2Double l2d;
    l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
#if __JVM_OS_IOS__
    JarBoxFile *lease = jarbox_file_acquire(runtime->jvm->session, (uint64_t)l2d.l);
    FILE *fd = lease ? lease->stream : NULL;
#else
    FILE *fd = (FILE *) (intptr_t) l2d.l;
#endif

    s32 cur = 0, end = 0;
    if (fd) {
        cur = ftell(fd);
        fseek(fd, (long) 0, SEEK_END);
        end = ftell(fd);
        fseek(fd, (long) cur, SEEK_SET);
    }
    push_int(runtime->stack, end - cur);
#if __JVM_OS_IOS__
    jarbox_file_put(lease);
#endif
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_available0  \n");
#endif
    return 0;
}

extern void os_set_file_length(FILE *file, s64 len);

s32 org_mini_fs_InnerFile_setLength0(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Long2Double l2d;
    l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
#if __JVM_OS_IOS__
    JarBoxFile *lease = jarbox_file_acquire(runtime->jvm->session, (uint64_t)l2d.l);
    FILE *fd = lease ? lease->stream : NULL;
#else
    FILE *fd = (FILE *) (intptr_t) l2d.l;
#endif
    l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s64 filelen = l2d.l;
    s32 ret = 0;
    if (fd) {
        s64 pos;
        ret = fseek(fd, 0, SEEK_END);
        if (!ret) {
            ret = ftell(fd);
            if (!ret) {
                if (filelen < pos) {
                    os_set_file_length(fd, filelen);
                } else {
                    u8 d = 0;
                    s64 i, imax = filelen - pos;
                    for (i = 0; i < imax; i++) {
                        fwrite(&d, 1, 1, fd);
                    }
                    fflush(fd);
                }
            }
        }
    }
    push_int(runtime->stack, ret);
#if __JVM_OS_IOS__
    jarbox_file_put(lease);
#endif
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_setLength0  \n");
#endif
    return 0;
}


s32 org_mini_fs_InnerFile_flush0(Runtime *runtime, JClass *clazz) {
    Long2Double l2d;
    l2d.l = localvar_getLong(runtime->localvar, 0);
#if __JVM_OS_IOS__
    JarBoxFile *lease = jarbox_file_acquire(runtime->jvm->session, (uint64_t)l2d.l);
    FILE *fd = lease ? lease->stream : NULL;
#else
    FILE *fd = (FILE *) (intptr_t) l2d.l;
#endif
    s32 ret = -1;
    if (fd) {
        ret = fflush(fd);
    }
    push_int(runtime->stack, ret);
#if __JVM_OS_IOS__
    jarbox_file_put(lease);
#endif
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_flush0  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_loadFS(Runtime *runtime, JClass *clazz) {
    Instance *name_arr = localvar_getRefer(runtime->localvar, 0);
    Instance *fd = localvar_getRefer(runtime->localvar, 1);
    s32 ret = RUNTIME_STATUS_NORMAL;
    if (name_arr) {
        Utf8String *filepath = utf8_create_part_c(name_arr->arr_body, 0, name_arr->arr_length);
        struct stat buf;
        ByteBuf *platformPath = bytebuf_create(0);
        s32 len = conv_utf8_2_platform_encoding(platformPath, filepath);
        if (len < 0) {
            Instance *exception = exception_create(JVM_EXCEPTION_ILLEGALARGUMENT, runtime);
            push_ref(runtime->stack, (__refer) exception);
            ret = RUNTIME_STATUS_EXCEPTION;
        } else {
            s32 state = stat(platformPath->buf, &buf);
            if (state == 0) {
                c8 *className = "org/mini/fs/InnerFileStat";
                c8 *ptr;
                ptr = getFieldPtr_byName_c(fd, className, "st_dev", "I", runtime);
                setFieldInt(ptr, buf.st_dev);
                ptr = getFieldPtr_byName_c(fd, className, "st_ino", "S", runtime);
                setFieldShort(ptr, buf.st_ino);
                ptr = getFieldPtr_byName_c(fd, className, "st_mode", "S", runtime);
                setFieldShort(ptr, buf.st_mode);
                ptr = getFieldPtr_byName_c(fd, className, "st_nlink", "S", runtime);
                setFieldShort(ptr, buf.st_nlink);
                ptr = getFieldPtr_byName_c(fd, className, "st_uid", "S", runtime);
                setFieldShort(ptr, buf.st_uid);
                ptr = getFieldPtr_byName_c(fd, className, "st_gid", "S", runtime);
                setFieldShort(ptr, buf.st_gid);
                ptr = getFieldPtr_byName_c(fd, className, "st_rdev", "S", runtime);
                setFieldShort(ptr, buf.st_rdev);
                ptr = getFieldPtr_byName_c(fd, className, "st_size", "J", runtime);
                setFieldLong(ptr, buf.st_size);
                ptr = getFieldPtr_byName_c(fd, className, "st_atime", "J", runtime);
                setFieldLong(ptr, buf.st_atime);
                ptr = getFieldPtr_byName_c(fd, className, "st_mtime", "J", runtime);
                setFieldLong(ptr, buf.st_mtime);
                ptr = getFieldPtr_byName_c(fd, className, "st_ctime", "J", runtime);
                setFieldLong(ptr, buf.st_ctime);
                ptr = getFieldPtr_byName_c(fd, className, "exists", "Z", runtime);
                setFieldByte(ptr, 1);
            }
            bytebuf_destroy(platformPath);
            utf8_destroy(filepath);
            push_int(runtime->stack, state);
        }
    }
    return ret;
}

s32 org_mini_fs_InnerFile_listDir(Runtime *runtime, JClass *clazz) {
    Instance *name_arr = localvar_getRefer(runtime->localvar, 0);
    if (name_arr) {
        Utf8String *filepath = utf8_create_part_c(name_arr->arr_body, 0, name_arr->arr_length);

        ArrayList *files = arraylist_create(0);
        DIR *dirp;
        struct dirent *dp;
        ByteBuf *platformPath = bytebuf_create(0);
        conv_utf8_2_platform_encoding(platformPath, filepath);
        dirp = opendir(platformPath->buf); // pointer to the opened directory
        if (dirp) {
            while ((dp = readdir(dirp)) != NULL) { // read the directory through the directory pointer
                if (strcmp(dp->d_name, ".") == 0) {
                    continue;
                }
                if (strcmp(dp->d_name, "..") == 0) {
                    continue;
                }
//                Utf8String *ustr = utf8_create_c(dp->d_name);
                Utf8String *ustr = utf8_create();
                conv_platform_encoding_2_utf8(ustr, dp->d_name);//
                Instance *jstr = jstring_create(ustr, runtime);
                instance_hold_to_thread(jstr, runtime);
                utf8_destroy(ustr);
                arraylist_push_back(files, jstr);
            }
            (void) closedir(dirp); // close the directory

            s32 i;
            Utf8String *ustr = utf8_create_c(STR_CLASS_JAVA_LANG_STRING);
            Instance *jarr = jarray_create_by_type_name(runtime, files->length, ustr, NULL);
            utf8_destroy(ustr);
            for (i = 0; i < files->length; i++) {
                __refer ref = arraylist_get_value(files, i);
                instance_release_from_thread(ref, runtime);
                jarray_set_field(jarr, i, (intptr_t) ref);
            }
            push_ref(runtime->stack, jarr);
        } else {
            push_ref(runtime->stack, NULL);
        }
        bytebuf_destroy(platformPath);
        arraylist_destroy(files);
        utf8_destroy(filepath);
    } else {
        push_ref(runtime->stack, NULL);
    }
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_listDir  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_listWinDrivers(Runtime *runtime, JClass *clazz) {
#if  defined(__JVM_OS_MAC__) || defined(__JVM_OS_LINUX__)

    push_ref(runtime->stack, NULL);

#else

#define MAX_PATH_BUF_LEN 120
    DWORD mydrives = MAX_PATH_BUF_LEN;// buffer length
    c8 lpBuffer[MAX_PATH_BUF_LEN];// buffer for drive string storage
    DWORD fillLen = GetLogicalDriveStrings(mydrives, lpBuffer);

    lpBuffer[fillLen] = '\0';
    s64 i;
    for (i = 0; i < fillLen; i++) {
        if (lpBuffer[i] == 0) {
            lpBuffer[i] = 0x20;
        }
    }
    Instance *jstr = jstring_create_cstr(lpBuffer, runtime);
    push_ref(runtime->stack, jstr);
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_getcwd(Runtime *runtime, JClass *clazz) {
    ByteBuf *platformPath = bytebuf_create(1024);

    __refer ret = getcwd(platformPath->buf, platformPath->_alloc_size);
    if (ret) {
        Utf8String *filepath = utf8_create();
        conv_platform_encoding_2_utf8(filepath, platformPath->buf);

        Instance *jstr = jstring_create(filepath, runtime);
        push_ref(runtime->stack, jstr);

        utf8_destroy(filepath);
    } else {
        push_ref(runtime->stack, NULL);
    }

    bytebuf_destroy(platformPath);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_getcwd  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_chmod(Runtime *runtime, JClass *clazz) {
    Instance *path_arr = localvar_getRefer(runtime->localvar, 0);
    s32 mode = localvar_getInt(runtime->localvar, 1);
    if (path_arr) {
        Utf8String *filepath = utf8_create_c(path_arr->arr_body);
        ByteBuf *platformPath = bytebuf_create(0);
        conv_utf8_2_platform_encoding(platformPath, filepath);

        s32 ret = chmod(platformPath->buf, mode);
        push_int(runtime->stack, ret);

        bytebuf_destroy(platformPath);
        utf8_destroy(filepath);
    } else {
        push_int(runtime->stack, -1);
    }
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_fullpath  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_rename0(Runtime *runtime, JClass *clazz) {
    Instance *old_arr = localvar_getRefer(runtime->localvar, 0);
    Instance *new_arr = localvar_getRefer(runtime->localvar, 1);
    if (old_arr && new_arr) {
        Utf8String *filepath = utf8_create_c(old_arr->arr_body);
        ByteBuf *oldPath = bytebuf_create(0);
        conv_utf8_2_platform_encoding(oldPath, filepath);
        utf8_clear(filepath);
        utf8_append_c(filepath, new_arr->arr_body);
        ByteBuf *newPath = bytebuf_create(0);
        conv_utf8_2_platform_encoding(newPath, filepath);

        s32 ret = rename(oldPath->buf, newPath->buf);
        push_int(runtime->stack, ret);

        bytebuf_destroy(oldPath);
        bytebuf_destroy(newPath);
        utf8_destroy(filepath);
    } else {
        push_int(runtime->stack, -1);
    }
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_rename0  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_getTmpDir(Runtime *runtime, JClass *clazz) {
    Utf8String *key = utf8_create_c("glfm.save.root");//mobile platform get the write privilege dir
    Utf8String *val = hashtable_get(runtime->jvm->sys_prop, key);//don't destroy the val

    Utf8String *tdir;
    if (val) {
        tdir = utf8_create_copy(val);
        utf8_append_c(tdir, "/tmp/");
        os_mkdir(utf8_cstr(tdir));
    } else {
        tdir = os_get_tmp_dir();
    }
    utf8_destroy(key);

    if (tdir) {
        Utf8String *utf8 = utf8_create();
        conv_platform_encoding_2_utf8(utf8, utf8_cstr(tdir));

        Instance *jstr = jstring_create(utf8, runtime);
        push_ref(runtime->stack, jstr);

        utf8_destroy(utf8);
        utf8_destroy(tdir);
    } else {
        push_ref(runtime->stack, NULL);
    }
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_getTmpDir  \n");
#endif
    return 0;
}


s32 org_mini_fs_InnerFile_mkdir0(Runtime *runtime, JClass *clazz) {
    Instance *path_arr = localvar_getRefer(runtime->localvar, 0);
    s32 ret = -1;
    if (path_arr) {
        Utf8String *filepath = utf8_create_c(path_arr->arr_body);
        ByteBuf *platformPath = bytebuf_create(0);
        conv_utf8_2_platform_encoding(platformPath, filepath);

        ret = os_mkdir(platformPath->buf);
        push_int(runtime->stack, ret);

        bytebuf_destroy(platformPath);
        utf8_destroy(filepath);
    } else {
        push_int(runtime->stack, ret);
    }
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_mkdir  \n");
#endif
    return 0;
}

extern s32 os_iswin();

s32 org_mini_fs_InnerFile_getOS(Runtime *runtime, JClass *clazz) {
    s32 win = os_iswin();
    push_int(runtime->stack, win);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_getOS  \n");
#endif
    return 0;
}

s32 org_mini_fs_InnerFile_delete0(Runtime *runtime, JClass *clazz) {
    Instance *path_arr = localvar_getRefer(runtime->localvar, 0);
    s32 ret = -1;
    if (path_arr) {
        Utf8String *filepath = utf8_create_c(path_arr->arr_body);
        ByteBuf *platformPath = bytebuf_create(0);
        conv_utf8_2_platform_encoding(platformPath, filepath);

        struct stat buf;
        stat(platformPath->buf, &buf);
        s32 a = S_ISDIR(buf.st_mode);
        if (a) {
            ret = rmdir(platformPath->buf);
        } else {
            ret = remove(platformPath->buf);
        }
        push_int(runtime->stack, ret);

        bytebuf_destroy(platformPath);
        utf8_destroy(filepath);
    } else {
        push_int(runtime->stack, ret);
    }
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_fs_InnerFile_delete0  \n");
#endif
    return 0;
}

//------------------------------------------------------------------------------------
//                              Zip
//------------------------------------------------------------------------------------

#if defined(JARBOX_RESOURCE_FAST) && JARBOX_RESOURCE_FAST
static s32 jb_resource_enabled0(Runtime *runtime,JClass *clazz) {
    JarBoxSession *s=runtime->jvm->session;
    push_int(runtime->stack,s&&s->resource_owner.ready);return 0;
}
static int jb_res_ascii(Utf8String *s) {
    if(!s||!s->data||s->length<=0||s->length>4096)return 0;
    for(int i=0;i<s->length;i++)if(s->data[i]<32||s->data[i]>126)return 0;
    return 1;
}
static s32 jb_resource_index0(Runtime *runtime,JClass *clazz) {
    Instance *a=localvar_getRefer(runtime->localvar,0),*b=localvar_getRefer(runtime->localvar,1);
    JarBoxSession *s=runtime->jvm->session;
    if(!s||!jb_resource_active(&s->resource_owner)||jarbox_session_phase(s)>=JARBOX_SESSION_STOPPING){
        push_int(runtime->stack,-2);return 0;
    }
    JBResourceOwner *o=&s->resource_owner;
    int result=-2;
    Utf8String *path=NULL,*name=NULL;
    if(!a||!b)goto done;
    path=utf8_create();name=utf8_create();
    if(!path||!name)goto done;
    jstring_2_utf8(a,path,runtime);jstring_2_utf8(b,name,runtime);
    if(!path->data||path->length<=0||path->length>=4096||
       memchr(path->data,0,path->length)||!jb_res_ascii(name))goto done;
    /* Admit only the exact owner path, validated at launch. No normalization. */
    const char *p=utf8_cstr(path),*n=utf8_cstr(name);
    if(!jb_resource_name_ok(n))goto done;
    const JBResourceArchive *admitted=jb_resource_admit(o,p);
    if(!admitted)goto done;
    result=zip_get_file_index(p,n);
    if(!jb_resource_recheck(admitted))result=-2;
    else if(result<0)result=-1;
done:
    jb_resource_count(o,result);
    if(path)utf8_destroy(path);if(name)utf8_destroy(name);
    push_int(runtime->stack,result);return 0;
}
#endif

s32 org_mini_zip_ZipFile_getEntryIndex0(Runtime *runtime, JClass *clazz) {
    Instance *zip_path_arr = localvar_getRefer(runtime->localvar, 0);
    Instance *name_arr = localvar_getRefer(runtime->localvar, 1);
    s32 ret = -1;
    if (zip_path_arr && name_arr) {

        ret = zip_get_file_index(zip_path_arr->arr_body, name_arr->arr_body);

    }
    push_int(runtime->stack, ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_zip_ZipFile_getEntryIndex0  \n");
#endif
    return 0;
}

s32 org_mini_zip_ZipFile_getEntrySize0(Runtime *runtime, JClass *clazz) {
    Instance *zip_path_arr = localvar_getRefer(runtime->localvar, 0);
    Instance *name_arr = localvar_getRefer(runtime->localvar, 1);
    s64 ret = -1;
    if (zip_path_arr && name_arr) {

        ret = zip_get_file_unzip_size(zip_path_arr->arr_body, name_arr->arr_body);

    }
    push_long(runtime->stack, ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_zip_ZipFile_getEntrySize0  \n");
#endif
    return 0;
}

typedef struct {
    Runtime *runtime;
    Instance *array;
    unsigned char empty_destination;
} JarBoxZipArray;

static void *jarbox_zip_allocate_java_array(s32 size, void *context) {
    JarBoxZipArray *read = context;
    // The VM allocation uses a signed 32-bit total including the header.
    if (size < 0 || size > INT32_MAX - instance_base_size()) return NULL;
    Instance *arr = jarray_create_by_type_index(read->runtime, size, DATATYPE_BYTE);
    if (!arr) return NULL;
    // Keep the Java array alive until extraction completes and the result
    // is published onto the operand stack, even on extraction failure.
    instance_hold_to_thread(arr, read->runtime);
    read->array = arr;
    return size ? (void *)arr->arr_body : &read->empty_destination;
}

#if defined(JARBOX_RESOURCE_FAST) && JARBOX_RESOURCE_FAST
static s32 jb_class_data_enabled0(Runtime *runtime,JClass *clazz) {
    JarBoxSession *s=runtime->jvm->session;
#if __JVM_OS_IOS__ && defined(JARBOX_CLASS_DATA_IOS) && JARBOX_CLASS_DATA_IOS
    /* Candidate-only feature. The archive owner is pinned before jvm_init. */
    push_int(runtime->stack,s&&s->resource_owner.admitted_mask==7);return 0;
#else
    const char *e=getenv("JARBOX_LAB_CLASS_DATA");
    push_int(runtime->stack,e&&!strcmp(e,"1")&&s&&s->resource_owner.admitted_mask==7);return 0;
#endif
}
static s32 jb_class_data0(Runtime *runtime,JClass *clazz) {
    Instance *a=localvar_getRefer(runtime->localvar,0),*b=localvar_getRefer(runtime->localvar,1);
    JarBoxSession *s=runtime->jvm->session;
    JarBoxZipArray read={.runtime=runtime};
    ByteBuf *class_bytes=NULL;
    Utf8String *path=NULL,*name=NULL;
    int success=0,absent=0;
    Instance *status=localvar_getRefer(runtime->localvar,2);
    if(!status||status->mb.type!=MEM_TYPE_ARR||status->mb.arr_type_index!=DATATYPE_INT||status->arr_length!=1||!status->arr_body){push_ref(runtime->stack,NULL);return 0;}
    ((s32*)status->arr_body)[0]=-2;
    if(!s||!jb_resource_active(&s->resource_owner)||jarbox_session_phase(s)>=JARBOX_SESSION_STOPPING){
        push_ref(runtime->stack,NULL);return 0;
    }
    JBResourceOwner *o=&s->resource_owner;
    __atomic_add_fetch(&o->data_calls,1,__ATOMIC_RELAXED);
    if(!a||!b)goto done;
    path=utf8_create();name=utf8_create();
    if(!path||!name)goto done;
    jstring_2_utf8(a,path,runtime);jstring_2_utf8(b,name,runtime);
    if(!path->data||path->length<=0||path->length>=4096||memchr(path->data,0,path->length)||!jb_res_ascii(name))goto done;
    const char *p=utf8_cstr(path),*n=utf8_cstr(name);
    if(!jb_resource_name_ok(n)||name->length<7||strcmp(n+name->length-6,".class"))goto done;
    const JBResourceArchive *admitted=jb_resource_admit(o,p);
    if(!admitted)goto done;
    class_bytes=bytebuf_create(16);
    if(!class_bytes)goto done;
    int cache_kind=0;
    int ret=zip_classpath_loadfile_stat_checked(p,n,class_bytes,&cache_kind,&admitted->identity);
    if(cache_kind==1)__atomic_add_fetch(&o->data_cache_hits,1,__ATOMIC_RELAXED);
    else if(cache_kind==2)__atomic_add_fetch(&o->data_cache_negative_hits,1,__ATOMIC_RELAXED);
    else __atomic_add_fetch(&o->data_cache_misses,1,__ATOMIC_RELAXED);
    int unchanged=jb_resource_recheck(admitted)&&jb_resource_active(o)&&
                  jarbox_session_phase(s)<JARBOX_SESSION_STOPPING;
    if(ret==0&&unchanged){
        void *destination=jarbox_zip_allocate_java_array((s32)class_bytes->wp,&read);
        if(destination&&(!class_bytes->wp||class_bytes->buf)){
            if(class_bytes->wp)memcpy(destination,class_bytes->buf,class_bytes->wp);
            success=jb_resource_recheck(admitted)&&jb_resource_active(o)&&
                    jarbox_session_phase(s)<JARBOX_SESSION_STOPPING;
        }
    }
    absent=ret==1&&unchanged&&jb_resource_recheck(admitted)&&jb_resource_active(o)&&
           jarbox_session_phase(s)<JARBOX_SESSION_STOPPING;
    ((s32*)status->arr_body)[0]=success?0:absent?1:-2;
done:
    __atomic_add_fetch(success?&o->data_hits:absent?&o->data_misses:&o->data_fallback,1,__ATOMIC_RELAXED);
    if(class_bytes)bytebuf_destroy(class_bytes);
    if(path)utf8_destroy(path);if(name)utf8_destroy(name);
    push_ref(runtime->stack,success?read.array:NULL);
    if(read.array)instance_release_from_thread(read.array,runtime);
    return 0;
}
#endif

s32 org_mini_zip_ZipFile_getEntry0(Runtime *runtime, JClass *clazz) {
    Instance *zip_path_arr = localvar_getRefer(runtime->localvar, 0);
    Instance *name_arr = localvar_getRefer(runtime->localvar, 1);
    JarBoxZipArray read = { .runtime = runtime };
    s32 ret = -1;
    if (zip_path_arr && name_arr) {
        ret = zip_loadfile_alloc(zip_path_arr->arr_body, name_arr->arr_body,
                                 jarbox_zip_allocate_java_array, &read);
    }
    push_ref(runtime->stack, ret == 0 ? read.array : NULL);
    if (read.array) instance_release_from_thread(read.array, runtime);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_zip_ZipFile_getEntry0  \n");
#endif
    return 0;
}

s32 org_mini_zip_ZipFile_putEntry0(Runtime *runtime, JClass *clazz) {
    Instance *zip_path_arr = localvar_getRefer(runtime->localvar, 0);
    Instance *name_arr = localvar_getRefer(runtime->localvar, 1);
    Instance *content_arr = localvar_getRefer(runtime->localvar, 2);
    s32 ret = -1;
    if (zip_path_arr && name_arr) {

        zip_savefile_mem(zip_path_arr->arr_body, name_arr->arr_body, content_arr ? content_arr->arr_body : NULL, content_arr ? content_arr->arr_length : 0);
        ret = 0;

    }
    push_int(runtime->stack, ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_zip_ZipFile_putEntry0  \n");
#endif
    return 0;
}

s32 org_mini_zip_ZipFile_fileCount0(Runtime *runtime, JClass *clazz) {
    Instance *zip_path_arr = localvar_getRefer(runtime->localvar, 0);

    s32 ret = 0;
    if (zip_path_arr) {

        ret = zip_filecount(zip_path_arr->arr_body);

    }
    push_int(runtime->stack, ret);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_zip_ZipFile_fileCount0  \n");
#endif
    return 0;
}

s32 org_mini_zip_ZipFile_listFiles0(Runtime *runtime, JClass *clazz) {
    Instance *zip_path_arr = localvar_getRefer(runtime->localvar, 0);
    s32 ret = -1;
    if (zip_path_arr) {

        ArrayList *list = zip_get_filenames(zip_path_arr->arr_body);
        if (list) {
            Utf8String *clustr = utf8_create_c(STR_CLASS_JAVA_LANG_STRING);
            Instance *jarr = jarray_create_by_type_name(runtime, list->length, clustr, NULL);
            utf8_destroy(clustr);
            instance_hold_to_thread(jarr, runtime);
            s32 i;
            for (i = 0; i < list->length; i++) {
                Utf8String *ustr = arraylist_get_value_unsafe(list, i);
                Instance *jstr = jstring_create(ustr, runtime);
                jarray_set_field(jarr, i, (s64) (intptr_t) jstr);
            }
            zip_destroy_filenames_list(list);
            instance_release_from_thread(jarr, runtime);
            push_ref(runtime->stack, jarr);
            ret = 0;
        }

    }
    if (ret == -1) {
        push_ref(runtime->stack, NULL);
    }
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_zip_ZipFile_listFiles0  \n");
#endif
    return 0;
}

s32 org_mini_zip_ZipFile_isDirectory0(Runtime *runtime, JClass *clazz) {
    Instance *zip_path_arr = localvar_getRefer(runtime->localvar, 0);
    s32 index = localvar_getInt(runtime->localvar, 1);
    s32 ret = -1;
    if (zip_path_arr) {

        ret = zip_is_directory(zip_path_arr->arr_body, index);

    }

    push_int(runtime->stack, ret);

#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_zip_ZipFile_isDirectory0  \n");
#endif
    return 0;
}

s32 org_mini_zip_ZipFile_extract0(Runtime *runtime, JClass *clazz) {
    Instance *zip_data = localvar_getRefer(runtime->localvar, 0);
    s32 ret = 0;
    ByteBuf *data = bytebuf_create(0);
    if (!data) ret = -1;
    else if (zip_data) {
        ret = zip_extract(zip_data->arr_body, zip_data->arr_length, data);
    }
    if (ret != 0 || !data || data->wp > INT32_MAX) {
        push_ref(runtime->stack, NULL);
    } else {
        Instance *byte_arr = jarray_create_by_type_index(runtime, data->wp, DATATYPE_BYTE);
        if (byte_arr && data->wp)
            bytebuf_read_batch(data, byte_arr->arr_body, (s32)data->wp);
        push_ref(runtime->stack, byte_arr);
    }
    bytebuf_destroy(data);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_zip_ZipFile_extract0  \n");
#endif
    return 0;
}

s32 org_mini_zip_ZipFile_compress0(Runtime *runtime, JClass *clazz) {
    Instance *data = localvar_getRefer(runtime->localvar, 0);
    s32 ret = 0;
    ByteBuf *zip_data = bytebuf_create(0);
    if (!zip_data) ret = -1;
    else if (data) {
        ret = zip_compress(data->arr_body, data->arr_length, zip_data);
    }
    if (ret != 0 || !zip_data || zip_data->wp > INT32_MAX) {
        push_ref(runtime->stack, NULL);
    } else {
        Instance *byte_arr = jarray_create_by_type_index(runtime, zip_data->wp, DATATYPE_BYTE);
        if (byte_arr && zip_data->wp)
            bytebuf_read_batch(zip_data, byte_arr->arr_body, (s32)zip_data->wp);
        push_ref(runtime->stack, byte_arr);
    }
    bytebuf_destroy(zip_data);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_zip_ZipFile_compress0  \n");
#endif
    return 0;
}

s32 org_mini_zip_ZipFile_gzipExtract0(Runtime *runtime, JClass *clazz) {
    Instance *gzip_data = localvar_getRefer(runtime->localvar, 0);
    s32 ret = 0;
    ByteBuf *data = bytebuf_create(0);
    if (!data) ret = -1;
    else if (gzip_data) {
        ret = gzip_extract(gzip_data->arr_body, gzip_data->arr_length, data);
    }
    if (ret != 0 || !data || data->wp > INT32_MAX) {
        push_ref(runtime->stack, NULL);
    } else {
        Instance *byte_arr = jarray_create_by_type_index(runtime, data->wp, DATATYPE_BYTE);
        if (byte_arr && data->wp)
            bytebuf_read_batch(data, byte_arr->arr_body, (s32)data->wp);
        push_ref(runtime->stack, byte_arr);
    }
    bytebuf_destroy(data);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_zip_ZipFile_gzipExtract0  \n");
#endif
    return 0;
}

s32 org_mini_zip_ZipFile_gzipCompress0(Runtime *runtime, JClass *clazz) {
    Instance *data = localvar_getRefer(runtime->localvar, 0);
    s32 ret = 0;
    ByteBuf *gzip_data = bytebuf_create(0);
    if (!gzip_data) ret = -1;
    else if (data) {
        ret = gzip_compress(data->arr_body, data->arr_length, gzip_data);
    }
    if (ret != 0 || !gzip_data || gzip_data->wp > INT32_MAX) {
        push_ref(runtime->stack, NULL);
    } else {
        Instance *byte_arr = jarray_create_by_type_index(runtime, gzip_data->wp, DATATYPE_BYTE);
        if (byte_arr && gzip_data->wp)
            bytebuf_read_batch(gzip_data, byte_arr->arr_body, (s32)gzip_data->wp);
        push_ref(runtime->stack, byte_arr);
    }
    bytebuf_destroy(gzip_data);
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_zip_ZipFile_gzipCompress0  \n");
#endif
    return 0;
}

s32 org_mini_crypt_XorCrypt_encrypt(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *data = localvar_getRefer(runtime->localvar, pos++);
    Instance *key = localvar_getRefer(runtime->localvar, pos++);
    if (data && key) {
        Instance *r = jarray_create_by_type_index(runtime, data->arr_length, DATATYPE_BYTE);
        s32 i, j, imax, jmax;
        for (i = 0, imax = data->arr_length; i < imax; i++) {
            u32 v = jarray_get_field(data, i) & 0xff;
            for (j = 0, jmax = key->arr_length; j < jmax; j++) {
                u32 k = jarray_get_field(key, j) & 0xff;

                u32 bitshift = k % 8;

                u32 v1 = (v << bitshift);
                u32 v2 = (v >> (8 - bitshift));
                v = (v1 | v2);

                v = (v ^ k) & 0xff;
            }
            jarray_set_field(r, i, v & 0xff);
        }
        push_ref(runtime->stack, r);
    } else {
        push_ref(runtime->stack, NULL);
    }
    return 0;
}

s32 org_mini_crypt_XorCrypt_decrypt(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *data = localvar_getRefer(runtime->localvar, pos++);
    Instance *key = localvar_getRefer(runtime->localvar, pos++);
    if (data && key) {
        Instance *r = jarray_create_by_type_index(runtime, data->arr_length, DATATYPE_BYTE);
        s32 i, j, imax;
        for (i = 0, imax = data->arr_length; i < imax; i++) {
            u32 v = jarray_get_field(data, i) & 0xff;
            for (j = key->arr_length - 1; j >= 0; j--) {
                u32 k = jarray_get_field(key, j) & 0xff;
                v = (v ^ k) & 0xff;

                u32 bitshift = k % 8;

                u32 v1 = (v >> bitshift);
                u32 v2 = (v << (8 - bitshift));
                v = (v1 | v2);

            }
            jarray_set_field(r, i, v & 0xff);
        }
        push_ref(runtime->stack, r);
    } else {
        push_ref(runtime->stack, NULL);
    }
    return 0;
}

static s32 jarbox_http_begin_native(Runtime *runtime, JClass *clazz) {
    (void)clazz;
    push_int(runtime->stack, jarbox_net_http_begin(runtime->jvm->session,
            localvar_getInt(runtime->localvar, 0), localvar_getInt(runtime->localvar, 1)));
    return 0;
}
static s32 jarbox_http_end_native(Runtime *runtime, JClass *clazz) {
    (void)clazz;
    push_int(runtime->stack, jarbox_net_http_end(runtime->jvm->session));
    return 0;
}
static s32 jarbox_http_status_native(Runtime *runtime, JClass *clazz) {
    (void)clazz;
    push_int(runtime->stack, jarbox_net_http_status());
    return 0;
}
static java_native_method METHODS_IO_TABLE[] = {
        {"java/net/HttpURLConnection", "jarboxHttpBegin", "(II)I", jarbox_http_begin_native},
        {"java/net/HttpURLConnection", "jarboxHttpEnd", "()I", jarbox_http_end_native},
        {"java/net/HttpURLConnection", "jarboxHttpTimedOut", "()I", jarbox_http_status_native},
        {"java/net/Socket", "jarboxConnect0", "([B[B[BII)I", jarbox_java_socket_connect_timeout},
        {"java/net/Socket", "jarboxShutdown0", "([BI)I", jarbox_java_socket_shutdown},
        {"java/net/Socket", "jarboxRead0", "([B[BII)I", jarbox_java_socket_read_stream},
        {"java/net/Socket", "jarboxReadByte0", "([B)I", jarbox_java_socket_read_byte},
        {"java/net/Socket", "jarboxWriteByte0", "([BI)I", org_mini_net_SocketNative_writeByte},
        {"org/mini/net/SocketNative", "open0",                "()[B",                             org_mini_net_SocketNative_open0},
        {"org/mini/net/SocketNative", "bind0",                "([B[B[BI)I",                       org_mini_net_SocketNative_bind0},
        {"org/mini/net/SocketNative", "connect0",             "([B[B[BI)I",                       org_mini_net_SocketNative_connect0},
        {"org/mini/net/SocketNative", "accept0",              "([B)[B",                           org_mini_net_SocketNative_accept0},
        {"org/mini/net/SocketNative", "readBuf",              "([B[BII)I",                        org_mini_net_SocketNative_readBuf},
        {"org/mini/net/SocketNative", "readByte",             "([B)I",                            org_mini_net_SocketNative_readByte},
        {"org/mini/net/SocketNative", "writeBuf",             "([B[BII)I",                        org_mini_net_SocketNative_writeBuf},
        {"org/mini/net/SocketNative", "writeByte",            "([BI)I",                           org_mini_net_SocketNative_writeByte},
        {"org/mini/net/SocketNative", "available0",           "([B)I",                            org_mini_net_SocketNative_available0},
        {"org/mini/net/SocketNative", "close0",               "([B)V",                            org_mini_net_SocketNative_close0},
        {"org/mini/net/SocketNative", "setOption0",           "([BIII)I",                         org_mini_net_SocketNative_setOption0},
        {"org/mini/net/SocketNative", "getOption0",           "([BI)I",                           org_mini_net_SocketNative_getOption0},
        {"org/mini/net/SocketNative", "getSockAddr",          "([BI)Ljava/lang/String;",          org_mini_net_SocketNative_getSockAddr},
        {"org/mini/net/SocketNative", "host2ip",              "([B)[B",                           org_mini_net_SocketNative_host2ip},
        {"org/mini/net/SocketNative", "sslc_construct_entry", "()[B",                             org_mini_net_SocketNative_sslc_construct_entry},
        {"org/mini/net/SocketNative", "sslc_init",            "([B)I",                            org_mini_net_SocketNative_sslc_init},
        {"org/mini/net/SocketNative", "sslc_wrap",            "([B[B[B)I",                        org_mini_net_SocketNative_sslc_wrap},
        {"org/mini/net/SocketNative", "sslc_connect",         "([B[B[B)I",                        org_mini_net_SocketNative_sslc_connect},
        {"org/mini/net/SocketNative", "sslc_close",           "([B)I",                            org_mini_net_SocketNative_sslc_close},
        {"org/mini/net/SocketNative", "sslc_read",            "([B[BII)I",                        org_mini_net_SocketNative_sslc_read},
        {"org/mini/net/SocketNative", "sslc_write",           "([B[BII)I",                        org_mini_net_SocketNative_sslc_write},
        {"org/mini/fs/InnerFile",     "openFile",             "([B[B)J",                          org_mini_fs_InnerFile_openFile},
        {"org/mini/fs/InnerFile",     "openFD",               "(I[B)J",                           org_mini_fs_InnerFile_openFD},
        {"org/mini/fs/InnerFile",     "fileno",               "(J)I",                             org_mini_fs_InnerFile_fileno},
        {"org/mini/fs/InnerFile",     "closeFile",            "(J)I",                             org_mini_fs_InnerFile_closeFile},
        {"org/mini/fs/InnerFile",     "read0",                "(J)I",                             org_mini_fs_InnerFile_read0},
        {"org/mini/fs/InnerFile",     "write0",               "(JI)I",                            org_mini_fs_InnerFile_write0},
        {"org/mini/fs/InnerFile",     "readbuf",              "(J[BII)I",                         org_mini_fs_InnerFile_readbuf},
        {"org/mini/fs/InnerFile",     "writebuf",             "(J[BII)I",                         org_mini_fs_InnerFile_writebuf},
        {"org/mini/fs/InnerFile",     "seek0",                "(JJ)I",                            org_mini_fs_InnerFile_seek0},
        {"org/mini/fs/InnerFile",     "available0",           "(J)I",                             org_mini_fs_InnerFile_available0},
        {"org/mini/fs/InnerFile",     "setLength0",           "(JJ)I",                            org_mini_fs_InnerFile_setLength0},
        {"org/mini/fs/InnerFile",     "flush0",               "(J)I",                             org_mini_fs_InnerFile_flush0},
        {"org/mini/fs/InnerFile",     "loadFS",               "([BLorg/mini/fs/InnerFileStat;)I", org_mini_fs_InnerFile_loadFS},
        {"org/mini/fs/InnerFile",     "listDir",              "([B)[Ljava/lang/String;",          org_mini_fs_InnerFile_listDir},
        {"org/mini/fs/InnerFile",     "getcwd",               "()Ljava/lang/String;",             org_mini_fs_InnerFile_getcwd},
        {"org/mini/fs/InnerFile",     "chmod",                "([BI)I",                           org_mini_fs_InnerFile_chmod},
        {"org/mini/fs/InnerFile",     "mkdir0",               "([B)I",                            org_mini_fs_InnerFile_mkdir0},
        {"org/mini/fs/InnerFile",     "getOS",                "()I",                              org_mini_fs_InnerFile_getOS},
        {"org/mini/fs/InnerFile",     "delete0",              "([B)I",                            org_mini_fs_InnerFile_delete0},
        {"org/mini/fs/InnerFile",     "rename0",              "([B[B)I",                          org_mini_fs_InnerFile_rename0},
        {"org/mini/fs/InnerFile",     "getTmpDir",            "()Ljava/lang/String;",             org_mini_fs_InnerFile_getTmpDir},
        {"org/mini/fs/InnerFile",     "listWinDrivers",       "()Ljava/lang/String;",             org_mini_fs_InnerFile_listWinDrivers},
#if defined(JARBOX_RESOURCE_FAST) && JARBOX_RESOURCE_FAST
        {"org/mini/vm/JarBoxResourceLab","enabled0","()Z",jb_resource_enabled0},
        {"org/mini/vm/JarBoxResourceLab","classDataEnabled0","()Z",jb_class_data_enabled0},
        {"org/mini/vm/JarBoxResourceLab","classData0","(Ljava/lang/String;Ljava/lang/String;[I)[B",jb_class_data0},
        {"org/mini/vm/JarBoxResourceLab","index0","(Ljava/lang/String;Ljava/lang/String;)I",jb_resource_index0},
#endif
        {"org/mini/zip/Zip",          "getEntry0",            "([B[B)[B",                         org_mini_zip_ZipFile_getEntry0},
        {"org/mini/zip/Zip",          "putEntry0",            "([B[B[B)I",                        org_mini_zip_ZipFile_putEntry0},
        {"org/mini/zip/Zip",          "getEntryIndex0",       "([B[B)I",                          org_mini_zip_ZipFile_getEntryIndex0},
        {"org/mini/zip/Zip",          "getEntrySize0",        "([B[B)J",                          org_mini_zip_ZipFile_getEntrySize0},
        {"org/mini/zip/Zip",          "fileCount0",           "([B)I",                            org_mini_zip_ZipFile_fileCount0},
        {"org/mini/zip/Zip",          "listFiles0",           "([B)[Ljava/lang/String;",          org_mini_zip_ZipFile_listFiles0},
        {"org/mini/zip/Zip",          "isDirectory0",         "([BI)I",                           org_mini_zip_ZipFile_isDirectory0},
        {"org/mini/zip/Zip",          "extract0",             "([B)[B",                           org_mini_zip_ZipFile_extract0},
        {"org/mini/zip/Zip",          "compress0",            "([B)[B",                           org_mini_zip_ZipFile_compress0},
        {"org/mini/zip/Zip",          "gzipExtract0",         "([B)[B",                           org_mini_zip_ZipFile_gzipExtract0},
        {"org/mini/zip/Zip",          "gzipCompress0",        "([B)[B",                           org_mini_zip_ZipFile_gzipCompress0},
        {"org/mini/crypt/XorCrypt",   "encrypt",              "([B[B)[B",                         org_mini_crypt_XorCrypt_encrypt},
        {"org/mini/crypt/XorCrypt",   "decrypt",              "([B[B)[B",                         org_mini_crypt_XorCrypt_decrypt},

};


void reg_net_native_lib(MiniJVM *jvm) {
    native_reg_lib(jvm, &(METHODS_IO_TABLE[0]), sizeof(METHODS_IO_TABLE) / sizeof(java_native_method));
}


#ifdef __cplusplus
}
#endif
