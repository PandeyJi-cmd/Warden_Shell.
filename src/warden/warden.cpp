#include "warden.hpp"

// struct Options{
//     long mem_mb = -1;
//     long cpu_sec = -1;
//     long wall_sec = -1;
//     int cmd_index = -1;
// };

void usage(){
    std::cerr<<"warden [options] -- [command args]"<<std::endl;
}


bool parse_args(int argc,char** argv,Options&opts){
    if(argc>=3){
        if(strcmp(argv[1],"--")==0){
            opts.cmd_index = 2; // start from here.
            return true;
        }
    }
    return false;

}


int to_exit_code(int status){
    if(WIFEXITED(status)){
        return WEXITSTATUS(status);
    }
    else if(WIFSIGNALED(status)){
        return 128 + WTERMSIG(status);
    }
    return 1;
}


int main(int argc,char** argv){
    Options opt;
    if(!parse_args(argc,argv,opt)){
        usage();
        return 2;
    }
    pid_t child = fork();
    if(child<0){
        ::perror("fork");
        return 1;
    }
    else if(child == 0){
        ::execvp(argv[opt.cmd_index],&argv[opt.cmd_index]);
        int saved = errno;
        ::perror(argv[opt.cmd_index]);
        if(saved == ENOENT){
            ::_exit(127);
        }
        else ::_exit(126);
    }
    int status=0;
    rusage ru{};
    while(wait4(child,&status,0,&ru)<0 && errno == EINTR);
    return to_exit_code(status);

}

