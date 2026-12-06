"""Focused Ping V1 checks; simulate kernel samples without network traffic.

Tests compile the exact production reader, including Darwin's milliseconds
conversion path, against a controlled registry and synthetic kernel clock.
On a Mac with an iPhoneOS SDK also check the real SDK's public TCP ABI.
"""
from pathlib import Path
import shutil, subprocess, tempfile, unittest
ROOT=Path(__file__).resolve().parents[2]
NET=ROOT/"J2MEEmulator/minijvm/utils/https/mbedtls/library/net_sockets.c"
UI=ROOT/"J2MEEmulator/UI/EmulatorView.swift"
BRIDGE=ROOT/"J2MEEmulator/NativeBridge/jvm_bridge.c"

def reader():
    s=NET.read_text()
    a=s.index("void jarbox_net_ping_mark(")
    b=s.index("void jarbox_net_release(",a)
    h=s.index("#define JBN_CLOSING")
    e=s.index("static inline unsigned jbn_close(",h)
    return s[h:e]+s[a:b]

PREFIX=r"""
#include <stdint.h>
#include <stddef.h>
#include <limits.h>
#include <pthread.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <assert.h>
typedef struct {int stopped;} JarBoxSession;
typedef struct {int fd;void *entry;} JarBoxNetLease;
typedef struct JarBoxNetFd {
    struct JarBoxNetFd *next;
    JarBoxSession *owner;
    int fd;
    _Alignas(8) uint64_t lease_state;
    unsigned ping_candidate;
    uint64_t ping_rxpackets,ping_last_poll_ms,ping_last_progress_ms;
} JarBoxNetFd;
static pthread_mutex_t jarbox_net_lock=PTHREAD_MUTEX_INITIALIZER;
static JarBoxNetFd *jarbox_net_fds;
static int http_scope;
static int jarbox_http_current(void){return http_scope;}
static int jarbox_net_owner_stopped(JarBoxSession *s){return s&&s->stopped;}
"""
MOCK=r"""
#ifndef __APPLE__
#define __APPLE__ 1
#endif
#define TCP_CONNECTION_INFO 0x106
struct tcp_connection_info {
    uint8_t tcpi_state;
    uint32_t tcpi_srtt;
    uint64_t tcpi_rxpackets;
};
static uint64_t clock_ms=1000;
static struct tcp_connection_info sample={4,82,100};
static int calls,failed,short_info,last_fd;
static int fake_clock(clockid_t id,struct timespec *t){
    (void)id;t->tv_sec=clock_ms/1000;t->tv_nsec=(clock_ms%1000)*1000000;return 0;
}
static int fake_get(int fd,int level,int opt,void *out,socklen_t *n){
    assert(level==IPPROTO_TCP&&opt==TCP_CONNECTION_INFO);
    ++calls;last_fd=fd;
    if(failed)return -1;
    *(struct tcp_connection_info *)out=sample;
    *n=short_info?1:sizeof(sample);
    return 0;
}
#define clock_gettime fake_clock
#define getsockopt fake_get
"""
MAIN=r"""
int main(void){
    JarBoxSession a={0},b={0};
    JarBoxNetFd y={.owner=&b,.fd=8},x={.next=&y,.owner=&a,.fd=7};
    JarBoxNetLease lx={7,&x},ly={8,&y};
    jarbox_net_fds=&x;
    assert(jarbox_net_ping_ms(&a,0)==-1&&calls==0);
    http_scope=1;jarbox_net_ping_mark(&a,&lx);assert(!x.ping_candidate);
    http_scope=0;jarbox_net_ping_mark(&a,&ly);assert(!y.ping_candidate);
    jarbox_net_ping_mark(&a,&lx);jarbox_net_ping_mark(&b,&ly);
    assert(jarbox_net_ping_ms(&a,1)==-1&&last_fd==7);
    clock_ms+=1000;sample.tcpi_rxpackets++;
    assert(jarbox_net_ping_ms(&a,0)==82&&last_fd==7);
    assert(jarbox_net_ping_ms(&b,1)==-1&&last_fd==8);
    clock_ms+=1000;sample.tcpi_rxpackets++;sample.tcpi_srtt=731;
    assert(jarbox_net_ping_ms(&a,0)==731);
    for(int i=0;i<5;i++){clock_ms+=1000;assert(jarbox_net_ping_ms(&a,0)==731);}
    clock_ms+=1000;assert(jarbox_net_ping_ms(&a,0)==-1);
    sample.tcpi_rxpackets++;clock_ms+=1000;assert(jarbox_net_ping_ms(&a,0)==731);
    clock_ms+=3000;assert(jarbox_net_ping_ms(&a,0)==-1);
    clock_ms+=1000;sample.tcpi_rxpackets++;assert(jarbox_net_ping_ms(&a,0)==731);
    JarBoxNetFd z={.next=&x,.owner=&a,.fd=9,.ping_candidate=1};
    jarbox_net_fds=&z;int prior=calls;assert(jarbox_net_ping_ms(&a,0)==-1&&calls==prior);
    z.lease_state=JBN_CLOSING;assert(jarbox_net_ping_ms(&a,0)==731);
    pthread_mutex_lock(&jarbox_net_lock);prior=calls;
    assert(jarbox_net_ping_ms(&a,0)==-1&&calls==prior);pthread_mutex_unlock(&jarbox_net_lock);
    sample.tcpi_state=5;assert(jarbox_net_ping_ms(&a,0)==-1);
    sample.tcpi_state=4;sample.tcpi_srtt=0;assert(jarbox_net_ping_ms(&a,0)==-1);
    sample.tcpi_srtt=25;short_info=1;assert(jarbox_net_ping_ms(&a,0)==-1);
    short_info=0;failed=1;assert(jarbox_net_ping_ms(&a,0)==-1);
    failed=0;a.stopped=1;prior=calls;assert(jarbox_net_ping_ms(&a,0)==-1&&calls==prior);
    return 0;
}
"""
class PingV1(unittest.TestCase):
    def test_native_reader_simulated_kernel(self):
        cc=shutil.which("cc")
        if not cc:self.skipTest("C compiler unavailable")
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"ping.c";p.write_text(PREFIX+MOCK+reader()+MAIN)
            exe=Path(d)/"ping"
            subprocess.run([cc,"-std=gnu11","-Wall","-Wextra","-Werror","-pthread",str(p),"-o",str(exe)],check=True,timeout=30)
            subprocess.run([str(exe)],check=True,timeout=10)
    def test_iphone_sdk_public_tcp_abi(self):
        if not shutil.which("xcrun"):self.skipTest("Apple SDK unavailable")
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"ping.c";p.write_text(PREFIX+"\n#include <netinet/tcp.h>\n"+reader())
            subprocess.run(["xcrun","--sdk","iphoneos","clang","-arch","arm64","-miphoneos-version-min=15.0","-std=gnu11","-Werror","-fsyntax-only",str(p)],check=True,timeout=30)
    def test_visible_frame_only_contract(self):
        ui=UI.read_text();bridge=BRIDGE.read_text()
        self.assertEqual(ui.count("jvm_bridge_ping_ms_for_token("),1)
        self.assertEqual(ui.count("self.updatePingForFrame(token: frame.token)"),1)
        self.assertIn("treo_mode_for_token(frame.token) == 0",ui)
        self.assertIn("UIApplication.shared.applicationState == .active",ui)
        self.assertIn("elapsed >= 1 || pingNeedsBaseline",ui)
        self.assertIn("jvm_bridge_visible_session_token()!=token||!jvm_bridge_scene_is_active()",bridge)
        self.assertNotIn("Timer(",ui)
        self.assertNotIn("CADisplayLink(",ui)
        self.assertIn("pingLabel.isUserInteractionEnabled = false",ui)
if __name__=="__main__":unittest.main()
