#ifndef EXECUTOR_HPP
#define EXECUTOR_HPP
#include "parser.hpp"
#include <cstdio>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <csignal>

int execute(const Pipeline&pipe);
bool handle_builtin(const Pipeline&pipe,int &last_status,bool &should_exit);
std::vector<char*> GetArgs(const Command&cmd);

#endif