"""Compile the exact native registry block and use real local sockets.

Tests owner stop, immediate peer EOF, late admission rejection, close/reuse,
final descriptor drain and cancellation of a blocked receive. No game server.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[2]
CORE=ROOT/"J2MEEmulator/minijvm/jvm"
NET=ROOT/"J2MEEmulator/minijvm/utils/https/mbedtls/library/net_sockets.c"
PRE=r"""
#define _POSIX_C_SOURCE 200809L
#include <sys/types.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "jarbox_net_lifecycle.h"
#include "jarbox_apple_send.h"
typedef struct {int fd;} mbedtls_net_context;
"""
MAIN=r"""
#define CHECK(x) do {if(!(x)){fprintf(stderr,"failure %d\n",__LINE__);return 1;}}while(0)
typedef struct {JarBoxSession *owner;int fd,signal;int result;} ConcurrentRead;
static void *blocked_reader(void *arg) {
    ConcurrentRead *r=arg;
    JarBoxNetLease lease;
    if(!jarbox_net_acquire(r->owner,&r->fd,&lease)) {
        r->result=-2;
        (void)write(r->signal,"x",1);
        return NULL;
    }
    (void)write(r->signal,"r",1);
    char c;
    r->result=(int)recv(lease.fd,&c,1,0);
    jarbox_net_release(&lease);
    return NULL;
}
int main(void){
    int va=1,vb=2;
    JarBoxSession *a=jarbox_session_create(&va), *b=jarbox_session_create(&vb);
    CHECK(a&&b);
    CHECK(jarbox_net_http_begin(a, 120, 75)==0);
    CHECK(jarbox_net_http_read_ms()==75);
    JarBoxNetScope http_prior=jarbox_net_scope_enter(a,0);
    CHECK(jarbox_net_scope.timeout_ms==120);
    jarbox_net_scope_leave(http_prior);
    CHECK(jarbox_net_http_begin(b,40,30)==0);
    CHECK(jarbox_net_http_read_ms()==30);
    CHECK(jarbox_net_http_fail(2,NULL)==1 && jarbox_net_http_status()==2);
    CHECK(jarbox_net_http_end(b)==2);
    CHECK(jarbox_net_http_read_ms()==75 && jarbox_net_http_status()==0);
    CHECK(jarbox_net_http_end(a)==0 && jarbox_net_http_read_ms()==0);
    int sa[2],sb[2],sc[2];
    CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,sa)==0);
    CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,sb)==0);
    JarBoxNetScope prior=jarbox_net_scope_enter(a,0);
    CHECK(jarbox_net_register(sa[0])==sa[0]);
    int copy=jarbox_net_duplicate_for_tls(sa[0]);
    CHECK(copy>=0&&copy!=sa[0]);
    jarbox_net_scope_leave(prior);
    prior=jarbox_net_scope_enter(b,0);
    CHECK(jarbox_net_register(sb[0])==sb[0]);
    CHECK(jarbox_net_duplicate_for_tls(sa[0])<0);
    jarbox_net_scope_leave(prior);
    // A timeout may shut down only a descriptor owned by that scope.
    CHECK(jarbox_net_http_begin(a,30,20)==0);
    CHECK(jarbox_net_http_fail(2,&sb[0])==1);
    char test=0;
    CHECK(send(sb[1],"x",1,0)==1 && recv(sb[0],&test,1,0)==1 && test=='x');
    CHECK(jarbox_net_http_fail(1,&sa[0])==1);
    CHECK(recv(sa[1],&test,1,0)==0);
    prior=jarbox_net_scope_enter(a,0);
    CHECK(jarbox_net_socket(AF_INET,SOCK_STREAM,0)<0);
    jarbox_net_scope_leave(prior);
    CHECK(jarbox_net_http_end(a)==2);
    CHECK(jarbox_net_stop_owner(a)==2);
    char c=0;
    CHECK(recv(sa[1],&c,1,0)==0);
    CHECK(send(sb[1],"b",1,0)==1&&recv(sb[0],&c,1,0)==1&&c=='b');
    CHECK(fcntl(sa[0],F_GETFD)>=0);
    prior=jarbox_net_scope_enter(a,0);
    CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,sc)==0);
    CHECK(jarbox_net_register(sc[0])==-1&&fcntl(sc[0],F_GETFD)<0);
    CHECK(jarbox_net_socket(AF_INET,SOCK_STREAM,0)<0);
    jarbox_net_scope_leave(prior);
    mbedtls_net_context ctx={copy};
    jarbox_net_close_context(&ctx,1);
    CHECK(ctx.fd==-1);
    jarbox_net_close_context(&ctx,1);
    CHECK(jarbox_net_release_owner(a)==1);
    CHECK(fcntl(sa[0],F_GETFD)<0);
    CHECK(jarbox_net_release_owner(a)==0);
    CHECK(send(sb[1],"c",1,0)==1&&recv(sb[0],&c,1,0)==1&&c=='c');
    mbedtls_net_context cb={sb[0]};
    jarbox_net_close_context(&cb,1);
    CHECK(jarbox_net_release_owner(b)==0);
    close(sa[1]);close(sb[1]);close(sc[1]);
    // Real TCP loopback: a connect deadline is enforced, blocking flags
    // restored on success, and stopping wakes the connected peer.
    int listener=socket(AF_INET,SOCK_STREAM,0);
    CHECK(listener>=0);
    struct sockaddr_in addr={0};
    addr.sin_family=AF_INET;
    // Darwin strict POSIX feature mode hides the BSD INADDR_LOOPBACK macro.
    CHECK(inet_pton(AF_INET,"127.0.0.1",&addr.sin_addr)==1);
    CHECK(bind(listener,(struct sockaddr*)&addr,sizeof(addr))==0);
    CHECK(listen(listener,2)==0);
    socklen_t sz=sizeof(addr);
    CHECK(getsockname(listener,(struct sockaddr*)&addr,&sz)==0);
    prior=jarbox_net_scope_enter(b,500);
    int fd=jarbox_net_socket(AF_INET,SOCK_STREAM,0);
    CHECK(fd>=0);
    CHECK(jarbox_net_connect_fd(fd,(struct sockaddr*)&addr,sz,jarbox_net_connect_deadline())==0);
    CHECK(!(fcntl(fd,F_GETFL)&O_NONBLOCK));
    int peer=accept(listener,NULL,NULL);
    CHECK(peer>=0);
    int fd2=jarbox_net_socket(AF_INET,SOCK_STREAM,0);
    CHECK(fd2>=0);
    CHECK(jarbox_net_connect_fd(fd2,(struct sockaddr*)&addr,sz,jarbox_net_now_ms()-1)<0 && errno==ETIMEDOUT);
    jarbox_net_scope_leave(prior);
    CHECK(jarbox_net_shutdown_fd(&fd,SHUT_WR)==0);
    CHECK(recv(peer,&c,1,0)==0);
    CHECK(send(peer,"d",1,0)==1&&recv(fd,&c,1,0)==1&&c=='d');
    CHECK(jarbox_net_stop_owner(b)==2);
    CHECK(jarbox_net_release_owner(b)==2);
    close(peer);close(listener);
    jarbox_session_release(a);jarbox_session_release(b);
    // Close while an I/O lease exists: descriptor cannot be recycled,
    // peer is woken, another owner cannot acquire the old connection.
    a=jarbox_session_create(&va);b=jarbox_session_create(&vb);
    CHECK(a&&b);
    int x[2];CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,x)==0);
    prior=jarbox_net_scope_enter(a,0);
    CHECK(jarbox_net_register(x[0])==x[0]);
    jarbox_net_scope_leave(prior);
    mbedtls_net_context cx={x[0]};
    JarBoxNetLease readlease,writelease,wrong;
    CHECK(!jarbox_net_acquire(b,&cx.fd,&wrong));
    CHECK(jarbox_net_find(x[0])!=NULL);
    CHECK(jarbox_net_acquire(a,&cx.fd,&readlease));
    CHECK(jarbox_net_acquire(a,&cx.fd,&writelease));
    jarbox_net_close_context(&cx,1);
    CHECK(cx.fd==-1 && fcntl(x[0],F_GETFD)>=0);
    CHECK(!jarbox_net_acquire(a,&cx.fd,&wrong));
    CHECK(recv(x[1],&c,1,0)==0 && recv(readlease.fd,&c,1,0)==0);
    int spare[2];CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,spare)==0);
    CHECK(spare[0]!=x[0] && spare[1]!=x[0]);
    jarbox_net_release(&readlease);
    CHECK(fcntl(x[0],F_GETFD)>=0);
    jarbox_net_release(&writelease);
    CHECK(fcntl(x[0],F_GETFD)<0);
    CHECK(jarbox_net_find(x[0])==NULL);
    CHECK(jarbox_net_release_owner(a)==0);
    CHECK(send(spare[0],"z",1,0)==1 && recv(spare[1],&c,1,0)==1 && c=='z');
    close(spare[0]);close(spare[1]);close(x[1]);
    // Pending native connect: another thread may close the Java handle
    // before publication. Never publish or recycle the candidate early.
    int opening=-1;
    CHECK(jarbox_net_open_begin(&opening));
    CHECK(!jarbox_net_open_begin(&opening));
    prior=jarbox_net_scope_enter(a,0);
    jarbox_net_scope_opening(&opening);
    int cp[2];CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,cp)==0);
    int candidate=jarbox_net_register(cp[0]);CHECK(candidate==cp[0]);
    jarbox_net_close_handle(&opening);
    CHECK(jarbox_net_open_cancelled() && opening==-3);
    CHECK(!jarbox_net_open_begin(&opening));
    CHECK(!jarbox_net_open_finish(a,&opening,&candidate,1));
    CHECK(candidate==cp[0] && opening==-3);
    mbedtls_net_context pending={candidate};jarbox_net_close_context(&pending,1);
    CHECK(fcntl(cp[0],F_GETFD)<0);
    close(cp[1]);jarbox_net_scope_leave(prior);
    // Normal success and retryable failure.
    opening=-1;CHECK(jarbox_net_open_begin(&opening));
    candidate=-1;CHECK(!jarbox_net_open_finish(a,&opening,&candidate,0)&&opening==-1);
    CHECK(jarbox_net_open_begin(&opening));
    prior=jarbox_net_scope_enter(a,0);
    CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,cp)==0);
    candidate=jarbox_net_register(cp[0]);CHECK(candidate==cp[0]);
    CHECK(jarbox_net_open_finish(a,&opening,&candidate,1)&&candidate==-1&&opening==cp[0]);
    jarbox_net_close_handle(&opening);CHECK(opening==-3 && fcntl(cp[0],F_GETFD)<0);
    close(cp[1]);jarbox_net_scope_leave(prior);
    // TCP accept: owner isolation, readiness, and close without fd reuse.
    int lf=socket(AF_INET,SOCK_STREAM,0);CHECK(lf>=0);
    struct sockaddr_in la={0};la.sin_family=AF_INET;
    CHECK(inet_pton(AF_INET,"127.0.0.1",&la.sin_addr)==1);
    CHECK(bind(lf,(struct sockaddr*)&la,sizeof(la))==0);
    CHECK(listen(lf,2)==0);
    socklen_t lasz=sizeof(la);CHECK(getsockname(lf,(struct sockaddr*)&la,&lasz)==0);
    CHECK(fcntl(lf,F_SETFL,fcntl(lf,F_GETFL)|O_NONBLOCK)==0);
    prior=jarbox_net_scope_enter(a,0);CHECK(jarbox_net_register(lf)==lf);jarbox_net_scope_leave(prior);
    int af=-1;
    CHECK(jarbox_net_accept_tcp(b,&lf,&af)==-1 && af==-1);
    CHECK(jarbox_net_accept_tcp(a,&lf,&af)==1 && af==-1);
    int peer2=socket(AF_INET,SOCK_STREAM,0);CHECK(peer2>=0);
    CHECK(connect(peer2,(struct sockaddr*)&la,lasz)==0);
    CHECK(jarbox_net_accept_tcp(a,&lf,&af)==0 && af>=0);
    CHECK(jarbox_net_find(af)->owner==a);
    CHECK(!(fcntl(af,F_GETFL)&O_NONBLOCK));
    CHECK(fcntl(lf,F_GETFL)&O_NONBLOCK);
    jarbox_net_close_handle(&lf);CHECK(lf==-3);
    CHECK(jarbox_net_accept_tcp(a,&lf,&candidate)==-1);
    CHECK(send(peer2,"x",1,0)==1);
    struct pollfd accepted_ready={af,POLLIN,0};
    CHECK(poll(&accepted_ready,1,1000)==1 && (accepted_ready.revents&POLLIN));
    CHECK(recv(af,&c,1,0)==1&&c=='x');
    jarbox_net_close_handle(&af);close(peer2);
    // A blocked receive in tab A must not stall tab B's transport.
    int pa[2],pb[2],syncpipe[2];
    CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,pa)==0);
    CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,pb)==0);
    CHECK(pipe(syncpipe)==0);
    prior=jarbox_net_scope_enter(a,0);CHECK(jarbox_net_register(pa[0])==pa[0]);jarbox_net_scope_leave(prior);
    prior=jarbox_net_scope_enter(b,0);CHECK(jarbox_net_register(pb[0])==pb[0]);jarbox_net_scope_leave(prior);
    ConcurrentRead reading={a,pa[0],syncpipe[1],-9};
    pthread_t reader;
    CHECK(pthread_create(&reader,NULL,blocked_reader,&reading)==0);
    CHECK(read(syncpipe[0],&c,1)==1 && c=='r');
    JarBoxNetLease independent;
    CHECK(jarbox_net_acquire(b,&pb[0],&independent));
    CHECK(send(independent.fd,"B",1,0)==1&&recv(pb[1],&c,1,0)==1&&c=='B');
    jarbox_net_release(&independent);
    jarbox_net_close_handle(&pa[0]);
    CHECK(pthread_join(reader,NULL)==0 && reading.result==0);
    CHECK(jarbox_net_acquire(b,&pb[0],&independent));
    CHECK(send(pb[1],"C",1,0)==1&&recv(independent.fd,&c,1,0)==1&&c=='C');
    jarbox_net_release(&independent);
    jarbox_net_close_handle(&pb[0]);close(pa[1]);close(pb[1]);close(syncpipe[0]);close(syncpipe[1]);
    // Deliberate hash collision with two distinct owners.
    int z[2];CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,z)==0);
    int hi=fcntl(z[0],F_DUPFD,z[0]+256);
    CHECK(hi>=0);
    // If a host already occupies the exact number, use the next matching one.
    if(jarbox_net_bucket(hi)!=jarbox_net_bucket(z[0])) {close(hi);hi=-1;}
    if(hi>=0) {
        prior=jarbox_net_scope_enter(a,0);CHECK(jarbox_net_register(z[0])==z[0]);jarbox_net_scope_leave(prior);
        prior=jarbox_net_scope_enter(b,0);CHECK(jarbox_net_register(hi)==hi);jarbox_net_scope_leave(prior);
        CHECK(jarbox_net_find(z[0])->owner==a && jarbox_net_find(hi)->owner==b);
        mbedtls_net_context zc={z[0]},hc={hi};
        jarbox_net_close_context(&zc,0);CHECK(!jarbox_net_find(z[0]) && jarbox_net_find(hi));
        jarbox_net_close_context(&hc,0);CHECK(!jarbox_net_find(hi));
    } else close(z[0]);
    close(z[1]);
    jarbox_session_release(a);jarbox_session_release(b);
    return 0;
}
"""
class SocketSessionLifecycleTest(unittest.TestCase):
    def test_registry_peer_eof_and_isolation(self):
        cc=shutil.which("cc")
        if not cc:self.skipTest("C compiler unavailable")
        source=NET.read_text()
        start=source.index("/* JARBOX_NET_LIFECYCLE_BEGIN")
        end=source.index("/* JARBOX_NET_LIFECYCLE_END",start)
        with tempfile.TemporaryDirectory() as td:
            c=Path(td)/"test.c";exe=Path(td)/"test"
            c.write_text(PRE+source[start:end]+MAIN)
            subprocess.run([cc,"-std=c11","-Wall","-Wextra","-pthread","-I",str(CORE),
                            str(c),"-o",str(exe)],check=True,timeout=30)
            subprocess.run([str(exe)],check=True,timeout=10)

    def test_stop_precedes_drain_and_gc_finalizers(self):
        bridge=(ROOT/"J2MEEmulator/NativeBridge/jvm_bridge.c").read_text()
        body=bridge.split("int jvm_bridge_request_stop_for_token(",1)[1].split("\n}",1)[0]
        self.assertIn("jarbox_net_stop_owner(owner->session)",body)
        self.assertLess(body.index("pthread_mutex_unlock(&g_bridge_lifecycle_lock)"),
                        body.index("jarbox_net_stop_owner(owner->session)"))
        self.assertLess(body.index("jarbox_net_stop_owner(owner->session)"),
                        body.index("jarbox_session_callback_done(held)"))
        destroy=(CORE/"jvm.c").read_text().split("void jvm_destroy(",1)[1].split("\ns32 call_main",1)[0]
        self.assertLess(destroy.index("jarbox_net_stop_owner"),destroy.index("thread_stop_all"))
        self.assertLess(destroy.index("gc_destroy(jvm)"),destroy.index("jarbox_net_release_owner"))
        self.assertLess(destroy.index("jarbox_net_release_owner"),destroy.index("jarbox_session_release"))

    def test_real_java_socket_native_abi_and_packaging(self):
        java=(ROOT/"J2MEEmulator/RuntimePatches/java/net/Socket.java").read_text()
        native=(CORE/"jni_io.c").read_text()
        for name,desc in (("jarboxConnect0","([B[B[BII)I"),("jarboxShutdown0","([BI)I"),
                          ("jarboxRead0","([B[BII)I"),("jarboxReadByte0","([B)I"),("jarboxWriteByte0","([BI)I")):
            self.assertIn("native int "+name,java)
            self.assertIn('{"java/net/Socket", "'+name+'", "'+desc+'"',native)
        self.assertIn("while (sent < len)",java)
        self.assertIn("int n = jarboxReadByte0(handle);",java)
        self.assertIn("jarboxWriteByte0(handle, b) != 1",java)
        self.assertNotIn("byte[] one",java)
        self.assertIn("public boolean isConnected() { return isConnected; }",java)
        self.assertIn("public synchronized boolean isClosed() { return fd == null; }",java)
        self.assertIn("public boolean isInputShutdown() { return inputShutdown; }",java)
        self.assertIn("public boolean isOutputShutdown() { return outputShutdown; }",java)
        self.assertIn("Socket.this.close()",java)
        self.assertIn("public synchronized OutputStream getOutputStream()",java)
        self.assertIn("public synchronized InputStream getInputStream()",java)
        self.assertIn("@Override public synchronized void write(byte[] b, int offset, int len)",java)
        self.assertIn("@Override public synchronized int read(byte[] b, int offset, int len)",java)
        self.assertIn("if (handle != null) SocketNative.close0(handle);",java)
        self.assertIn("jarbox_net_open_begin(&ctx->fd)",native)
        self.assertIn("jarbox_net_open_finish(runtime->jvm->session,&ctx->fd,&candidate.fd",native)
        self.assertIn("jarbox_net_close_handle(&ctx->fd)",native)
        self.assertIn("throw new SocketTimeoutException",java)
        self.assertIn("ntohs(a->sin_port)",native)
        self.assertIn("ntohs(a->sin6_port)",native)
        ci=(ROOT/"codemagic.yaml").read_text()
        self.assertIn('comm -23 "$RUNNER_TEMP/socket-old-api"',ci)
        self.assertIn('jar uf "$jars/minijvm_rt.jar" -C "$socket_new" .',ci)

if __name__=="__main__":unittest.main()
