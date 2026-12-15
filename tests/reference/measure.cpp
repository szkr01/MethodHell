// Linux-only process measurement. Runs in a small parent to avoid inheriting
// the benchmark driver's memory footprint in the child's peak RSS.
#include <chrono>
#include <cstdio>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
int main(int argc,char**argv){
    if(argc!=2)return 1;
    auto start=std::chrono::steady_clock::now();
    auto pid=fork();if(pid<0)return 1;
    if(pid==0){execl(argv[1],argv[1],nullptr);_exit(127);}
    int status;rusage usage{};if(wait4(pid,&status,0,&usage)<0)return 1;
    double secs=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    std::fprintf(stderr,"%.9f %ld\n",secs,usage.ru_maxrss);
    return WIFEXITED(status)?WEXITSTATUS(status):1;
}
