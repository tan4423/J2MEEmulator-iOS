"""Compile exact production transport helpers against scripted I/O and OS poll.

No external connections, MIDlet execution, or fabricated game responses.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
IO = ROOT / "J2MEEmulator/minijvm/jvm/jni_io.c"
NET = ROOT / "J2MEEmulator/minijvm/utils/https/mbedtls/library/net_sockets.c"
VM = ROOT / "J2MEEmulator/minijvm/jvm/interpreter.c"
STUB = r"""
#define _POSIX_C_SOURCE 200809L
#include "jarbox_game_health.h"
#include <stdint.h>
#include <stdio.h>
#include <limits.h>
typedef int32_t s32;
typedef int64_t s64;
typedef uint8_t u8;
typedef struct { int fd; } NetCtx;
typedef NetCtx mbedtls_net_context;
typedef struct { NetCtx contex; s32 rcv_time_out; int non_block; } VmSock;
typedef struct { int is_interrupt,is_stop; } Thread;
typedef struct { JarBoxGameHealth game_health; } Treo;
typedef struct { Treo treo_state; unsigned network_stopping; } Session;
typedef struct { Session *session; } VM;
typedef struct { Thread *thrd_info; VM *jvm; } Runtime;
static VM vm;
static void jthread_block_exit(Runtime *r){(void)r;}
typedef struct {int fd;void *entry;} JarBoxNetLease;
static int jarbox_net_acquire(Session *s,int *fd,JarBoxNetLease *l){(void)s;l->fd=*fd;l->entry=0;return *fd>=0;}
static void jarbox_net_release(JarBoxNetLease *l){l->fd=-1;}
#define MBEDTLS_ERR_SSL_TIMEOUT -10
#define MBEDTLS_ERR_SSL_WANT_READ -11
#define MBEDTLS_ERR_SSL_WANT_WRITE -12
static int steps[16], n, pos, maxwait, now, interrupt_after;
static Thread th;
static int http_read_ms, http_failure;
static int jarbox_net_http_read_ms(void) {return http_read_ms;}
static int jarbox_net_http_status(void) {return http_failure;}
static int jarbox_net_http_fail(int kind,int *fd) {
    (void)fd;
    if (!http_read_ms) return 0;
    http_failure=kind;
    return 1;
}
static s64 nanoTime(void) { return (s64)now * 1000000; }
static void thrd_yield(void) { now++; }
static int next(u8 *p, int wait) {
    if (wait > maxwait) maxwait = wait;
    if (pos >= n) return 0;
    int r = steps[pos++];
    if (r == MBEDTLS_ERR_SSL_TIMEOUT) now += wait;
    if (r > 0 && p) *p = 0; // valid received NUL
    if (interrupt_after && pos >= interrupt_after) th.is_interrupt = 1;
    return r;
}
static int jarbox_net_recv_now(NetCtx *ctx, u8 *p, int nbytes) {(void)ctx;(void)nbytes;return next(p,0);}
static int mbedtls_net_recv_timeout(NetCtx *ctx, u8 *p, int nbytes, int wait) {(void)ctx;(void)nbytes;return next(p,wait);}
static int jarbox_net_send_slice(NetCtx *ctx,const u8 *p,int nbytes,int wait){(void)ctx;(void)p;(void)nbytes;return next(0,wait);}
static void reset(int a,int b,int c,int d,int size) {
    steps[0]=a;steps[1]=b;steps[2]=c;steps[3]=d;
    n=size;pos=now=maxwait=interrupt_after=th.is_interrupt=0;
}
"""
MAIN = r"""
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failure line %d\n",__LINE__); return 1; } } while(0)
int main(void) {
    VmSock s = {0}; Runtime rt = {&th,&vm}; u8 b[8] = {42};
    reset(MBEDTLS_ERR_SSL_WANT_READ,1,0,0,2);
    CHECK(sock_recv(&s,b,1,&rt)==1 && pos==2 && b[0]==0);
    CHECK(jarbox_socket_byte_result(1,b[0])==0);
    reset(MBEDTLS_ERR_SSL_WANT_READ,1,0,0,2);
    s.non_block=1;
    CHECK(sock_recv(&s,b,1,&rt)==0 && pos==1);
    CHECK(jarbox_socket_byte_result(0,0)==-2);
    s.non_block=0;s.rcv_time_out=250;
    reset(MBEDTLS_ERR_SSL_TIMEOUT,MBEDTLS_ERR_SSL_TIMEOUT,MBEDTLS_ERR_SSL_TIMEOUT,0,3);
    CHECK(sock_recv(&s,b,1,&rt)==-2 && now==250 && maxwait==100);
    reset(MBEDTLS_ERR_SSL_TIMEOUT,1,0,0,2);interrupt_after=1;
    CHECK(sock_recv(&s,b,1,&rt)==-1 && pos==1);
    reset(1,0,0,0,1);interrupt_after=1;
    CHECK(sock_recv_impl(&s,b,1,&rt,1)==1 && pos==1 && b[0]==0);
    reset(0,0,0,0,1);
    CHECK(sock_recv(&s,b,1,&rt)==-1 && jarbox_socket_byte_result(-1,0)==-1);
    reset(-99,0,0,0,1);
    CHECK(sock_recv_impl(&s,b,1,&rt,1)==-3);
    reset(0,0,0,0,1);
    CHECK(sock_recv_impl(&s,b,1,&rt,1)==-1);
    reset(1,0,0,0,1);
    CHECK(sock_recv(&s,b,0,&rt)==0 && pos==0);
    CHECK(sock_send(&s,b,0,&rt)==0 && pos==0);
    reset(MBEDTLS_ERR_SSL_WANT_WRITE,1,0,0,2);
    CHECK(sock_send(&s,b,1,&rt)==1 && pos==2);
    s.non_block=1;reset(MBEDTLS_ERR_SSL_WANT_WRITE,1,0,0,2);
    CHECK(sock_send(&s,b,1,&rt)==0 && pos==1);
    s.non_block=0;reset(2,0,0,0,1);
    CHECK(sock_send(&s,b,8,&rt)==2 && pos==1);
    reset(MBEDTLS_ERR_SSL_WANT_WRITE,1,0,0,2);interrupt_after=1;
    CHECK(sock_send(&s,b,1,&rt)==-1 && pos==1 && maxwait==100);
    Session owner={0};vm.session=&owner;owner.network_stopping=1;
    reset(1,0,0,0,1);
    CHECK(sock_send(&s,b,1,&rt)==-1 && pos==0);
    CHECK(sock_recv_impl(&s,b,1,&rt,1)==-3 && pos==0);
    vm.session=0;
    http_read_ms=25;
    reset(MBEDTLS_ERR_SSL_TIMEOUT,0,0,0,1);
    CHECK(sock_recv(&s,b,1,&rt)==-1 && now==25 && http_failure==2);
    CHECK(sock_recv(&s,b,1,&rt)==-1 && pos==1);
    CHECK(sock_send(&s,b,1,&rt)==-1 && pos==1);
    http_read_ms=http_failure=0;
    CHECK(jarbox_socket_range_valid(8,8,0));
    CHECK(jarbox_socket_range_valid(8,3,5));
    CHECK(!jarbox_socket_range_valid(8,3,6));
    CHECK(!jarbox_socket_range_valid(8,-1,1));
    CHECK(!jarbox_socket_range_valid(8,1,INT_MAX));
    CHECK(!jarbox_socket_range_valid(8,INT_MAX,1));
    return 0;
}
"""
POLL_STUB = r"""
#include <stdint.h>
#include <limits.h>
#include <stddef.h>
#include <errno.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include "jarbox_apple_send.h"
#include <fcntl.h>
#include <unistd.h>
typedef struct { int fd; } mbedtls_net_context;
#define MBEDTLS_ERR_NET_INVALID_CONTEXT -1
#define MBEDTLS_ERR_SSL_TIMEOUT -2
#define MBEDTLS_ERR_SSL_WANT_READ -3
#define MBEDTLS_ERR_NET_RECV_FAILED -4
#define MBEDTLS_ERR_NET_CONN_RESET -5
#define MBEDTLS_ERR_SSL_WANT_WRITE -6
#define MBEDTLS_ERR_NET_SEND_FAILED -7

"""
POLL_MAIN = r"""
int main(void) {
    int pair[2]; unsigned char b=0;
    if(socketpair(AF_UNIX,SOCK_STREAM,0,pair))return 1;
    mbedtls_net_context early={pair[0]};
    if(jarbox_net_recv_now(&early,&b,1)!=MBEDTLS_ERR_SSL_WANT_READ)return 6;
    if(write(pair[1],"q",1)!=1 || jarbox_net_recv_ready(pair[0],&b,1)!=1 || b!='q')return 7;
    if(fcntl(pair[0],F_GETFL)&O_NONBLOCK)return 8;
    int high=fcntl(pair[0],F_DUPFD,FD_SETSIZE+16);
    mbedtls_net_context ctx={high>=0?high:pair[0]};
    if(mbedtls_net_recv_timeout(&ctx,&b,1,2)!=MBEDTLS_ERR_SSL_TIMEOUT)return 2;
    if(write(pair[1],"x",1)!=1 || mbedtls_net_recv_timeout(&ctx,&b,1,20)!=1 || b!='x')return 3;
    close(pair[1]);
    if(mbedtls_net_recv_timeout(&ctx,&b,1,20)!=0)return 4;
    if(high>=0)close(high);
    close(pair[0]);
    if(mbedtls_net_recv_timeout(&ctx,&b,1,20)!=MBEDTLS_ERR_NET_INVALID_CONTEXT)return 5;
    return 0;
}
"""

class SocketTransportContractTest(unittest.TestCase):
    def compile_run(self, program):
        cc = shutil.which("cc")
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as td:
            src, exe = Path(td)/"transport.c", Path(td)/"transport"
            src.write_text(program)
            subprocess.run([cc,"-std=c11","-O1","-Wall","-Wextra","-I",str(IO.parent),str(src),"-o",str(exe)],check=True,timeout=30)
            subprocess.run([str(exe)],check=True,timeout=10)

    def test_retry_timeout_cancel_and_byte_semantics(self):
        source = IO.read_text()
        a = source.index("static s32 sock_recv_raw(")
        b = source.index("\ns32 org_mini_net_SocketNative_readBuf(",a)
        self.compile_run(STUB+source[a:b]+MAIN)
        self.assertIn("push_int(runtime->stack, jarbox_socket_byte_result(ret, b));",source)
        self.assertEqual(source.count("jarbox_socket_range_valid(jbyte_arr->arr_length, offset, count)"),2)

    def test_first_read_attempt_and_native_return_are_separate(self):
        source = IO.read_text()
        a = source.index("static int jarbox_socket_note_read_begin(")
        b = source.index("static void jarbox_socket_note_io(", a)
        stub = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef int32_t s32;
typedef struct { unsigned char net_read_started_once, non_block; s32 rcv_time_out; } VmSock;
static int scoped, notes;
static char last[160];
static s32 jarbox_net_http_read_ms(void) { return scoped; }
static void jvm_bridge_note_net_trace(const char *event) {
    ++notes;
    snprintf(last, sizeof(last), "%s", event);
}
"""
        main = r"""
int main(void) {
    VmSock a = {0}, b = {0};
    a.rcv_time_out = 500;
    if (jarbox_socket_note_read_begin(&a, 0, 0) || notes) return 1;
    int first = jarbox_socket_note_read_begin(&a, 1, 1);
    if (!first || notes != 1 || !strstr(last, "timeout_ms=500")) return 2;
    if (jarbox_socket_note_read_begin(&a, 4, 0) || notes != 1) return 3;
    jarbox_socket_note_read_return(0, 7);
    if (notes != 1) return 4;
    jarbox_socket_note_read_return(first, -1);
    if (notes != 2 || !strstr(last, "native_return:result=-1")) return 5;
    scoped = 25;
    if (!jarbox_socket_note_read_begin(&b, 9, 0) || notes != 3 ||
        !strstr(last, "timeout_ms=25")) return 6;
    return 0;
}
"""
        self.compile_run(stub + source[a:b] + main)
        for function in ("org_mini_net_SocketNative_readBuf",
                         "org_mini_net_SocketNative_readByte",
                         "jarbox_java_socket_read_stream"):
            body = source.split(function + "(Runtime *runtime, JClass *clazz) {", 1)[1]
            body = body.split("\n}", 1)[0]
            self.assertLess(body.index("jarbox_socket_note_read_begin"),
                            body.index("jthread_block_enter"))
            self.assertLess(body.index("jthread_block_enter"),
                            body.index("jarbox_socket_note_read_return"))
            self.assertLess(body.index("jarbox_socket_note_read_return"),
                            body.index("jarbox_rx_block_exit"))

    def test_poll_timeout_eof_and_high_descriptor_when_available(self):
        source = NET.read_text()
        a = source.index("#if defined(__APPLE__) || defined(__linux__)\nstatic int jarbox_net_recv_ready(")
        b = source.index("\n/*",a)
        self.compile_run(POLL_STUB+source[a:b]+POLL_MAIN)

    def test_send_backpressure_and_partial_counts_real_socket(self):
        source = NET.read_text()
        a = source.index("/* JARBOX_SEND_SLICE_BEGIN */")
        b = source.index("/* JARBOX_SEND_SLICE_END */",a)
        main = r"""
int main(void){
    int pair[2];unsigned char data[4096]={0};
    if(socketpair(AF_UNIX,SOCK_STREAM,0,pair))return 1;
    mbedtls_net_context ctx={pair[0]};
#if defined(__APPLE__)
    if(jarbox_apple_prepare_send(pair[0]))return 10;
    struct timeval actual={0};
    socklen_t actual_len=sizeof(actual);
    if(getsockopt(pair[0],SOL_SOCKET,SO_SNDTIMEO,&actual,&actual_len)||
       (actual.tv_sec==0&&actual.tv_usec<=0))return 11;
#endif
    int size=4096;
    if(setsockopt(pair[0],SOL_SOCKET,SO_SNDBUF,&size,sizeof(size)))return 2;
    int total=0,n;
    while(total<1024*1024){
        n=jarbox_net_send_slice(&ctx,data,sizeof(data),0);
        if(n==MBEDTLS_ERR_SSL_WANT_WRITE)break;
        if(n<=0||n>(int)sizeof(data))return 3;
        total+=n;
    }
    if(total<=0||total>=1024*1024)return 4;
    if(jarbox_net_send_slice(&ctx,data,1,2)!=MBEDTLS_ERR_SSL_WANT_WRITE)return 5;
    int got=0;
    while(got<total){
        n=(int)read(pair[1],data,total-got>(int)sizeof(data)?sizeof(data):(size_t)(total-got));
        if(n<=0)return 6;
        got+=n;
    }
    data[0]=173;
    if(jarbox_net_send_slice(&ctx,data,1,100)!=1)return 7;
    if(read(pair[1],data,1)!=1||data[0]!=173)return 8;
    if(fcntl(pair[0],F_GETFL)&O_NONBLOCK)return 9;
    close(pair[0]);close(pair[1]);return 0;
}
"""
        self.compile_run(POLL_STUB+source[a:b]+main)

    def test_missing_symbols_and_popup_trace_are_not_four_pc_only(self):
        source = VM.read_text()
        self.assertIn("treo_diag_version_gate(runtime, ca)",source)
        self.assertIn("treo_diag_popup_origin(pruntime, method)",source)
        self.assertIn("reject[0] == op_aconst_null",source)
        self.assertIn("reject[1] == op_putstatic_ref",source)
        self.assertIn("target += 4;",source)
        self.assertIn("index >= clazz->constant_item_count",source)
        self.assertIn("item->tag != CONSTANT_METHOD_REF",source)
        self.assertIn('"vm_missing_method"',source)
        self.assertIn('"vm_missing_field:',source)
        self.assertIn("cmr = NULL; // invokedynamic",source)

if __name__ == "__main__":
    unittest.main()
