#include "warden.hpp"



// interface : warden [-m MB] [-t CPU_SEC] [-w WALL_SEC] [-v] [--] command [args..]
// expanded long form: --mem  --cpu        --wall         --verbose  -- commands.
void print(Options &opt){
    if(opt.mem_mb!=-1) fprintf(stderr,"mem - %ld\n",opt.mem_mb);
    if(opt.cpu_sec!=-1) fprintf(stderr,"cpu_sec - %ld\n",opt.cpu_sec);
    if(opt.wall_sec!=-1) fprintf(stderr,"wall_sec - %ld\n",opt.wall_sec);

}
static bool bad_value(const char* opt, const char* text, const char* expected) {
    std::cerr << "warden: invalid value for " << opt << ": '" << text
              << "' (expected " << expected << ")\n";
    return false;
}


void usage(){
    std::cerr<<"warden [options] -- [command args]"<<std::endl;
}

bool parse_positive(const char * optargs,long max,long& value){

    // convert optarg to a valur passed to value.
    if((*optargs)<'0' || (*optargs)>'9') return false;
    errno = 0;
    char * end;
    long v = strtol(optargs,&end,10);
    if((*end) !='\0'  || errno == ERANGE) return false;
    if(v<1 || v>max) return false;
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
            case 'm': if(!parse_positive(optarg,MAX_MEM_MB,opts.mem_mb)) return bad_value("-m",optarg,"1..""1048756 MB");break;
            case 't': if(!parse_positive(optarg,MAX_CPU_SC,opts.cpu_sec)) return bad_value("-c",optarg,"1..""1048756 s"); break;
            case 'w': if(!parse_positive(optarg,MAX_WALL_SC,opts.wall_sec)) return bad_value("-w",optarg,"1..""1048756 s"); break;
            case 'v': opts.verbose = true; break;
            case ':': std::cerr << "warden: option '-" << (char)optopt << "' requires a value\n";return false ;
            case '?': if (optopt) std::cerr << "warden: unknown option '-" << (char)optopt << "'\n";
                      else        std::cerr << "warden: unknown option '" << argv[optind - 1] << "'\n";
                      return false;
        }
    }
    if(optind >= argc) return false ;// no cmd is there return false;
    opts.cmd_index = optind;
    return true;
}
// Sets one resource limit; returns false (after printing why) if the kernel refuses.
static bool set_limit(int resource, rlim_t soft, rlim_t hard, const char* name) {
    rlimit rl;
    rl.rlim_cur = soft;
    rl.rlim_max = hard;
    if (setrlimit(resource, &rl) < 0) {
        std::cerr << "warden: cannot set " << name << " limit: " << strerror(errno) << "\n";
        return false;
    }
    return true;
}

// Called in the child, just before execvp. Only applies the options that were given.
static bool apply_limits(const Options& opt) {
    if (opt.mem_mb > 0) {
        rlim_t bytes = static_cast<rlim_t>(opt.mem_mb) * 1024 * 1024;
        if (!set_limit(RLIMIT_AS, bytes, bytes, "memory")) return false;
    }
    if (opt.cpu_sec > 0) {
        rlim_t secs = static_cast<rlim_t>(opt.cpu_sec);
        // soft N -> SIGXCPU, hard N+1 -> SIGKILL if the program ignores SIGXCPU
        if (!set_limit(RLIMIT_CPU, secs, secs + 1, "CPU time")) return false;
    }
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





// seconds from a monotonic clock, used for wall time
static double now_sec() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

// best guess at WHY a signal killed the program, given the limits we set
static const char* signal_reason(int sig, const Options& opt) {
    switch (sig) {
        case SIGXCPU: return "CPU time limit exceeded (-t)";
        case SIGKILL: return "killed: wall-clock limit, the OOM killer, or an outside kill -9";
        case SIGSEGV:
        case SIGBUS:
        case SIGABRT:
            return opt.mem_mb > 0 ? "crashed; possibly an allocation failed because of the -m limit"
                                  : "crashed";
        case SIGPIPE: return "wrote to a pipe whose reader had gone away";
        case SIGINT:  return "interrupted (Ctrl-C)";
        case SIGTERM: return "asked to terminate";
        default:      return "";
    }
}

static void print_report(const Options& opt, int status, const rusage& ru, double wall) {
    std::fprintf(stderr, "\n================ [warden report] ================\n");
    if (WIFEXITED(status)) {
        std::fprintf(stderr, " status       : exited with code %d\n", WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        int sig = WTERMSIG(status);
        std::fprintf(stderr, " status       : killed by signal %d (%s)%s\n", sig, strsignal(sig),
                     WCOREDUMP(status) ? ", core dumped" : "");
        const char* why = signal_reason(sig, opt);
        if (*why) std::fprintf(stderr, " reason       : %s\n", why);
    }
    std::fprintf(stderr, " wall time    : %.3f s\n", wall);
    std::fprintf(stderr, " user CPU     : %ld.%06ld s\n", (long)ru.ru_utime.tv_sec, (long)ru.ru_utime.tv_usec);
    std::fprintf(stderr, " system CPU   : %ld.%06ld s\n", (long)ru.ru_stime.tv_sec, (long)ru.ru_stime.tv_usec);
    std::fprintf(stderr, " peak memory  : %ld KB (%.1f MB)\n", ru.ru_maxrss, ru.ru_maxrss / 1024.0);
    std::fprintf(stderr, " page faults  : %ld major, %ld minor\n", ru.ru_majflt, ru.ru_minflt);
    if (opt.mem_mb > 0)  std::fprintf(stderr, " limit -m     : %ld MB\n", opt.mem_mb);
    if (opt.cpu_sec > 0) std::fprintf(stderr, " limit -t     : %ld s\n", opt.cpu_sec);
    std::fprintf(stderr, "=================================================\n");
}


int main(int argc,char** argv){
    Options opt;
    if(!parse_args(argc,argv,opt)){
        usage();
        return 2;
    }
    if(opt.verbose){
        // print the settings first.
        print(opt);
    }
    double start = now_sec();
    pid_t child = fork();
    if(child<0){
        ::perror("fork");
        return 1;
    }
    else if(child == 0){
        if(!apply_limits(opt)) ::_exit(1);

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
    double wall = now_sec()-start;
    if(opt.verbose || WIFSIGNALED(status)) print_report(opt,status,ru,wall);
    return to_exit_code(status);

}

