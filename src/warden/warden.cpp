#include "warden.hpp"



// interface : warden [-m MB] [-t CPU_SEC] [-w WALL_SEC] [-v] [--] command [args..]
// expanded long form: --mem  --cpu        --wall         --verbose  -- commands.

static bool bad_value(const char* opt, const char* text, const char* expected) {
    std::cerr << "warden: invalid value for " << opt << ": '" << text
              << "' (expected " << expected << ")\n";
    return false;
}


void usage(){
    std::cerr<<"warden [options] -- [command args]"<<std::endl;
    std::cerr<<"interface : warden [-m MB] [-t CPU_SEC] [-w WALL_SEC] [-v] [--] command [args..]"<<
    "\nexpanded long form: --mem  --cpu        --wall         --verbose  -- commands."<<
    std::endl;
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
    // Different Maximum.
    std::map<char,std::string>cases;     
    cases['m'] = std::to_string(MAX_MEM_MB)+" MB";
    cases['t'] = std::to_string(MAX_CPU_SC)+" Sec";
    cases['w'] = std::to_string(MAX_WALL_SC)+" Sec";
    
    int c; //store the current char .
    while ((c = getopt_long(argc, argv, "+:m:t:w:v", longopts, nullptr)) != -1) {
        switch (c) {
            case 'm': if(!parse_positive(optarg,MAX_MEM_MB,opts.mem_mb)) return bad_value("-m",optarg,cases['m'].c_str());break;
            case 't': if(!parse_positive(optarg,MAX_CPU_SC,opts.cpu_sec)) return bad_value("-t",optarg,cases['t'].c_str()); break;
            case 'w': if(!parse_positive(optarg,MAX_WALL_SC,opts.wall_sec)) return bad_value("-w",optarg,cases['w'].c_str()); break;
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
    if (setrlimit(resource, &rl) < 0) { // set the limit.
        std::cerr << "warden: cannot set " << name << " limit: " << strerror(errno) << "\n";
        return false;
    }
    return true;
}

// Called in the child, just before execvp. Only applies the options that were given.
static bool apply_limits(const Options& opt) {
    if (opt.mem_mb > 0) { // to set virtual memory limit not resident memory
        rlim_t bytes = static_cast<rlim_t>(opt.mem_mb) * 1024 * 1024;
        if (!set_limit(RLIMIT_AS, bytes, bytes, "memory")) return false;
    }
    if (opt.cpu_sec > 0) {
        rlim_t secs = static_cast<rlim_t>(opt.cpu_sec);
        // soft N -> SIGXCPU, hard N+1 -> SIGKILL if the program ignores SIGXCPU
        if (!set_limit(RLIMIT_CPU, secs, secs + 1, "CPU time")) return false; // we have a strict limit here but in whole number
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






volatile pid_t g_child = -1;
volatile sig_atomic_t g_timed_out = 0;
// seconds from a monotonic clock, used for wall time
static double now_sec() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

// best guess at WHY a signal killed the program, given the limits we set
static const char* signal_reason(int sig, const Options& opt) {
    if (g_timed_out) return "Wall time exceeded.";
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
    if (opt.wall_sec > 0) std::fprintf(stderr," limit -w     : %ld s\n",opt.wall_sec);
    std::fprintf(stderr, "=================================================\n");
}
 // for SIGALARM to make sure that the alarm is caught and the child is forced to kill so that we are able to stop the child from going beyond time limit.
void sigcheck(int ){
    g_timed_out =1;
    if(g_child >0) kill(-g_child,SIGKILL);
}


int main(int argc,char** argv){
    struct sigaction sa{};
    sa.sa_handler = sigcheck;
    sigemptyset(&sa.sa_mask);

    if(sigaction(SIGALRM,&sa,nullptr)<0) {perror("sigaction");return 1;}
    Options opt;
    if(!parse_args(argc,argv,opt)){
        usage();
        return 2;
    }
    
    double start = now_sec();
    pid_t child = fork();
    if(child<0){
        ::perror("fork");
        return 1;
    }
    else if(child == 0){
        if(::setpgid(0,0)<0){
            ::perror("setpgid");
            ::_exit(1);
        }
        if(!apply_limits(opt)) ::_exit(1);

        ::execvp(argv[opt.cmd_index],&argv[opt.cmd_index]);
        int saved = errno;
        ::perror(argv[opt.cmd_index]);
        if(saved == ENOENT){
            ::_exit(127);
        }
        else ::_exit(126);
    }
    if (::setpgid(child, child) < 0 && errno != EACCES && errno != ESRCH) {
        ::perror("warden: setpgid");
    }
    if(opt.wall_sec !=-1){
        // set the limit.
        g_child = child;
        alarm(opt.wall_sec);
    }
    int status=0;
    rusage ru{};
     // we are waiting as wait4 is a blocking call so it waits until there is a signal check which calls SIGKILL. or the child is exit.
    while(wait4(child,&status,0,&ru)<0 && errno == EINTR);
    g_child =-1;
    alarm(0);
    double wall = now_sec()-start;
    if(opt.verbose || WIFSIGNALED(status)) print_report(opt,status,ru,wall);
    int sig = WTERMSIG(status);
    if(WIFSIGNALED(status) && (sig == SIGBUS || sig == SIGSEGV)){
        printf("Do you wish to run gdb? [y/n]\n");
        char x;
        std::cin>>x;
        if(x == 'y'){
            pid_t gdb_pid = fork();
            if(gdb_pid < 0){
                perror("warden : fork");
                return 125;
            }
            else if( gdb_pid == 0){
                int count = argc - opt.cmd_index + 1; // "gdb" + remaining args
                char **new_argv = new char*[count + 1];
                std::string s="gdb";
                new_argv[0] = s.data();
                for (int i = 0; i < count - 1; i++)
                    new_argv[i + 1] = argv[opt.cmd_index + i];
                new_argv[count] = NULL;
                ::execvp(new_argv[0],new_argv);
                delete []new_argv;
                ::perror("gdb");
                int saved = errno;
                if(saved == ENOENT)
                    ::_exit(127);
                else
                    ::_exit(126);
            }
            else {
                int gdb_status;
                while (waitpid(gdb_pid, &gdb_status, 0) < 0 && errno == EINTR);
            }
        }
    }
    return to_exit_code(status);

}

