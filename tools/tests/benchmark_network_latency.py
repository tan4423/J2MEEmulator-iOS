"""Real TCP loopback transport latency, no Internet or game traffic.

Extracts actual production V2 send/receive helpers. Reports distribution;
never treats shared-runner timing as a correctness gate or a device result.
"""
import pathlib
import subprocess
import tempfile
from test_socket_transport_contract import NET, POLL_STUB

C=r"""
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <pthread.h>
#define N 4000
static uint64_t tick(void){
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t))abort();
    return (uint64_t)t.tv_sec*1000000000ull+t.tv_nsec;
}
static int cmp(const void *a,const void *b){
    uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;
    return x<y?-1:x>y?1:0;
}
static void report(const char *name,uint64_t *v){
    qsort(v,N,sizeof(*v),cmp);
    printf("%s n=%d p50_us=%.3f p95_us=%.3f p99_us=%.3f max_us=%.3f\n",
        name,N,v[N/2]/1000.0,v[N*95/100]/1000.0,v[N*99/100]/1000.0,v[N-1]/1000.0);
}
static int pair_tcp(int *a,int *b){
    int l=socket(AF_INET,SOCK_STREAM,0);if(l<0)return -1;
    struct sockaddr_in addr={0};
    addr.sin_family=AF_INET;
    if(inet_pton(AF_INET,"127.0.0.1",&addr.sin_addr)!=1)abort();
    if(bind(l,(struct sockaddr*)&addr,sizeof(addr))||listen(l,1))abort();
    socklen_t len=sizeof(addr);
    if(getsockname(l,(struct sockaddr*)&addr,&len))abort();
    *a=socket(AF_INET,SOCK_STREAM,0);if(*a<0)abort();
    if(connect(*a,(struct sockaddr*)&addr,len))abort();
    *b=accept(l,0,0);close(l);if(*b<0)abort();
    int on=1;
#if defined(__APPLE__)
    if(jarbox_apple_prepare_send(*a)||jarbox_apple_prepare_send(*b))abort();
#endif
    if(setsockopt(*a,IPPROTO_TCP,TCP_NODELAY,&on,sizeof(on))||
       setsockopt(*b,IPPROTO_TCP,TCP_NODELAY,&on,sizeof(on)))abort();
    return 0;
}
/* A previous architecture's readiness-first shape, not a historical
 * build. Queued-data measurement starts after poll confirms readability. */
static int poll_first(int fd,unsigned char *b){
    struct pollfd p={fd,POLLIN,0};
    if(poll(&p,1,1000)!=1)return -1;
    return (int)recv(fd,b,1,MSG_DONTWAIT);
}
static void *echo(void *arg){
    int fd=*(int*)arg;unsigned char b;
    while(recv(fd,&b,1,0)==1){
        if(send(fd,&b,1,0)!=1)abort();
    }
    return 0;
}
int main(void){
    int a,b;if(pair_tcp(&a,&b))return 1;
    mbedtls_net_context ctx={a};
    static uint64_t direct[N],legacy[N],roundtrip[N],raw[N];
    unsigned char out=0,got=0;
    for(int i=-200;i<N;i++){
        for(int turn=0;turn<2;turn++){
            int fast=(i+turn)&1;
            out=(unsigned char)i;
            if(send(b,&out,1,0)!=1)abort();
            struct pollfd p={a,POLLIN,0};
            if(poll(&p,1,1000)!=1)abort();
            uint64_t start=tick();
            int n=fast?mbedtls_net_recv_timeout(&ctx,&got,1,1000):poll_first(a,&got);
            uint64_t elapsed=tick()-start;
            if(n!=1||got!=out)abort();
            if(i>=0)(fast?direct:legacy)[i]=elapsed;
        }
    }
    pthread_t t;if(pthread_create(&t,0,echo,&b))abort();
    for(int i=-200;i<N;i++){
        for(int turn=0;turn<2;turn++){
            int fast=(i+turn)&1;
            out=(unsigned char)i;
            uint64_t start=tick();
            int n=fast?jarbox_net_send_slice(&ctx,&out,1,100): (int)send(a,&out,1,0);
            if(n!=1)abort();
            n=fast?mbedtls_net_recv_timeout(&ctx,&got,1,1000):poll_first(a,&got);
            uint64_t elapsed=tick()-start;
            if(n!=1||got!=out)abort();
            if(i>=0)(fast?roundtrip:raw)[i]=elapsed;
        }
    }
    shutdown(a,SHUT_RDWR);pthread_join(t,0);close(a);close(b);
    report("queued_poll_first",legacy);report("queued_v2",direct);
    report("echo_poll_first",raw);report("echo_v2",roundtrip);
    return 0;
}
"""
def main():
    s=NET.read_text()
    a=s.index("#if defined(__APPLE__) || defined(__linux__)\nstatic int jarbox_net_recv_ready(")
    b=s.index("\n/*",a)
    c=s.index("/* JARBOX_SEND_SLICE_BEGIN */")
    d=s.index("/* JARBOX_SEND_SLICE_END */",c)
    with tempfile.TemporaryDirectory() as td:
        p=pathlib.Path(td)/"latency.c"; exe=p.with_suffix("")
        p.write_text("#define _POSIX_C_SOURCE 200809L\n"+POLL_STUB+s[a:b]+s[c:d]+C)
        subprocess.run(["cc","-std=c11","-O2","-pthread","-I",str(pathlib.Path(__file__).resolve().parents[2]/"J2MEEmulator/minijvm/jvm"),str(p),"-o",str(exe)],check=True,timeout=30)
        subprocess.run([str(exe)],check=True,timeout=30)
if __name__=="__main__": main()
