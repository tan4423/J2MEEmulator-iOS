#ifndef JARBOX_APPLE_SEND_H
#define JARBOX_APPLE_SEND_H
/* Darwin's MSG_DONTWAIT does not cover every send-buffer wait.
 * Configure a socket-level safety bound once at owner admission.
 * No per-send option changes, no changes to O_NONBLOCK, no artificial
 * delay when writable. This is a backpressure/stop safety bound, not a
 * Java application write deadline. */
#if defined(__APPLE__)
#include <sys/socket.h>
#include <sys/time.h>
static inline int jarbox_apple_prepare_send(int fd) {
    int type=0;
    socklen_t len=sizeof(type);
    if(getsockopt(fd,SOL_SOCKET,SO_TYPE,&type,&len)!=0)return -1;
    if(type!=SOCK_STREAM)return 0;
    struct timeval limit={0,100000};
    return setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&limit,sizeof(limit));
}
#endif
#endif
