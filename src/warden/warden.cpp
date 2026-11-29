#include "warden.hpp"

// struct Options{
//     long mem_mb = -1;
//     long cpu_sec = -1;
//     long wall_sec = -1;
//     int cmd_index = -1;
// };



// interface : warden [-m MB] [-t CPU_SEC] [-w WALL_SEC] [-v] [--] command [args..]
// expanded long form: --mem  --cpu        --wall         --verbose  -- commands.


void usage(){
    std::cerr<<"warden [options] -- [command args]"<<std::endl;
}

bool parse_positive(char * optarg,long& value){
    // convert optarg to a valur passed to value.
    if(*optarg == '-') {
        return false;
    }
    // create a long number that only takes int.
    uint64_t v=0;
    while(*optarg){
        if(*optarg >= '0' && *optarg <='9'){
            v = v*10 + (*optarg -'0');
        }
        else if(*optarg) {
            return false;
        }
        optarg++;
    }
    if(v>LLONG_MAX) return false;
    value = v;
    return true;

}
bool parse_args(int argc,char** argv,Options&opts){
    // using getopt_long to parse the commands.

    static const option longopts[] = {
        {"mem",     required_argument, nullptr, 'm'},
        {"cpu",     required_argument, nullptr, 't'},
        {"wall",    required_argument, nullptr, 'w'},
        {"verbose", no_argument,       nullptr, 'v'},
        {nullptr, 0, nullptr, 0}
    };
    opterr = 0;                // to prevent the library to print the error for this library.       
    int c;
    while ((c = getopt_long(argc, argv, "+:m:t:w:v", longopts, nullptr)) != -1) {
        switch (c) {
            case 'm': if(!parse_positive(optarg,opts.mem_mb)) return false;break;
            case 't': if(!parse_positive(optarg,opts.cpu_sec)) return false; break;
            case 'w': if(!parse_positive(optarg,opts.wall_sec)) return false; break;
            case 'v': opts.verbose = true; break;
            case ':': return false ;
            case '?': return false;
        }
    }
    if(optind >= argc) return false ;// no cmd is there return false;
    opts.cmd_index = optind;
    return true;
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

