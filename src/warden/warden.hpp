#ifndef WARDEN_GUARD
#define WARDEN_GUARD
#include <iostream>
#include <cstdio>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <csignal>
#include <string>
#include <unistd.h>
#include <cassert>
#include <string.h>
#include <sys/resource.h>
struct Options{
    long mem_mb = -1;
    long cpu_sec = -1;
    long wall_sec = -1;
    int cmd_index = -1;
};
void usage();
bool parse_args(int argc,char** argv,Options&opts);
int to_exit_code(int status);
#endif