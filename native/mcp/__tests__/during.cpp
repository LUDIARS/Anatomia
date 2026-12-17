// Separate probe link only. Inject a transient inventory change immediately
// before the final event check, after the real cached verdict was computed.
#include <fcntl.h>
#include <cstdio>
#include <poll.h>
#include <unistd.h>
extern "C" int __real_poll(pollfd*,nfds_t,int);
extern "C" int __wrap_poll(pollfd* fds,nfds_t n,int timeout) {
    static int checks=0;
    if (n==1 && timeout==0 && ++checks==3) {
        if (access("projects.json",F_OK)==0) {
            const char* target=access("other/.git/index",F_OK)==0 ? "other" : "projects.json";
            if (rename(target,"interrupted") || rename("interrupted",target)) _exit(89);
            if (write(2,"injected\n",9)!=9) _exit(88);
            return __real_poll(fds,n,timeout);
        }
        const char* path="repo/src/cache/late.cpp";
        int fd=open(path,O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW,0600);
        if (fd<0 || close(fd)!=0 || unlink(path)!=0) _exit(87);
        if (write(2,"injected\n",9)!=9) _exit(88);
    }
    return __real_poll(fds,n,timeout);
}
