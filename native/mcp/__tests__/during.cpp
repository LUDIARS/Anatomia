// Separate probe link only. Inject a transient inventory change immediately
// before the final event check, after the real cached verdict was computed.
#include <fcntl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <poll.h>
#include <unistd.h>
extern "C" int __real_poll(pollfd*,nfds_t,int);
extern "C" int __wrap_poll(pollfd* fds,nfds_t n,int timeout) {
    static int checks=0;
    if (n!=1 || timeout!=0) return __real_poll(fds,n,timeout);
    ++checks;
    if (access("repo/.git/index",F_OK)==0 && access("other/.git/index",F_OK)==0) {
        // Pause after ID resolution. The test queues a second request without
        // the probe reading any of its bytes or changing the dispatch order.
        if (checks==2) {
            if (write(2,"resolved\n",9)!=9) _exit(90);
            pollfd pending{STDIN_FILENO,POLLIN,0};
            if (__real_poll(&pending,1,10000)!=1 || !(pending.revents&POLLIN)) _exit(91);
            if (write(2,"injected\n",9)!=9) _exit(92);
        }
        return __real_poll(fds,n,timeout);
    }
    if (std::getenv("WARM_VERIFY")) {
        if (checks==5) {
            const char* midx="repo/.git/objects/pack/multi-pack-index";
            const char* target=access(midx,F_OK)==0 ? midx : "repo/.git/objects";
            if (rename(target,"held-objects") || rename("held-objects",target)) _exit(96);
            if (write(2,"injected\n",9)!=9) _exit(97);
        }
        return __real_poll(fds,n,timeout);
    }
    if (checks==3) {
        if (const char* mode=std::getenv("SNAPSHOT_EDIT")) {
            // Probe only. The test supplies a private, disposable Git tree.
            const char* path=std::strcmp(mode,"index")==0 ? "repo/.git/index" : "repo/src/cache/a.cpp";
            int file=open(path,O_RDWR|O_NOFOLLOW);
            char old;
            if (file<0 || pread(file,&old,1,0)!=1) _exit(93);
            char changed=old^1;
            if (pwrite(file,&changed,1,0)!=1 || pwrite(file,&old,1,0)!=1 || close(file)!=0) _exit(94);
            if (write(2,"restored\n",9)!=9) _exit(95);
            return __real_poll(fds,n,timeout);
        }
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
