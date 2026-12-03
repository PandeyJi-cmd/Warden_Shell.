#include "executor.hpp"
#include "LineReader.hpp"
#include <string.h>
bool apply_redirections(const std::vector<Redirect>&redirections){
    for(const Redirect &rdr:redirections){
        // check the fd. 
        int flags=0;
        if(rdr.kind == Kind::Read){
            flags = O_RDONLY;
        }
        else if(rdr.kind == Kind::Append){
            flags = O_WRONLY | O_CREAT | O_APPEND;
        }
        else {
            flags = O_WRONLY | O_CREAT | O_TRUNC;
        }

        int file_fd = ::open(rdr.path.c_str(),flags,0644);
        if(file_fd<0) {
            ::perror(rdr.path.c_str());
            return false;
        }
        if(file_fd != rdr.fd){
            if(::dup2(file_fd,rdr.fd)<0){
            ::perror("dup2");
                ::close(file_fd);
                return false;
            }
            ::close(file_fd);
        }
    }
    return true;
}
bool handle_builtin(const Pipeline&pipe,int &last_status,bool &should_exit){
    if(pipe.size()!=1 || pipe[0].argv.empty() ) return false;
    auto &argv = pipe[0].argv;
    int status =last_status;
    if(argv[0]=="exit"){
        if(argv.size()>2){
            std::cerr<<"exit : Too Many Arguments"<<std::endl;
            status=2;
            should_exit = false;
        }
        else if(argv.size()==1){
            // only exit just exit the code.
            should_exit = true;
        }
        else{
            // if size is 2 we need the code to return.
            try{

                size_t pos=0;
                
                long code = std::stol(argv[1],&pos);
                if((pos) == argv[1].size()){
                    status = code; // this is the status.
                    should_exit = true;
                }
                else{
                    std::cerr<<"exit : Wrong arguments"<<std::endl;
                    status =1;
                }
            }
            catch(const std::exception &){
                std::cerr<<"exit :: Wrong arguments"<<std::endl;
                status=1;
            }
        }
        last_status = status;
        return true;
    }
    if(argv[0]=="cd"){
        if(argv.size()>2){
            // dont change the path.
            std::cerr<<"cd : Please enter only the Directory path"<<std::endl;
            status = 1;
        }
        else if(argv.size()==2){
            std::string path = argv[1];
            // create the directory if it does not exist .
            if(::chdir(path.c_str()) <0){
                ::perror(path.c_str());
                status =1;
            }
            else status =0;
            // done changed the path
        }
        else{
            char * path ;
            if((path = getenv("HOME"))==nullptr){
                std::cerr<<"cd : Home not set"<<std::endl;
                status =1;
            }
            else if((::chdir(path)<0)){
                ::perror(path);
                status =1;
            }
        }
        // do nothing if only cd is passed.
        last_status =status;
        return true;

    }
    if(argv[0]=="history"){
        show_history();
        last_status = 0;
        return true;
    }
    return false;
}
int execute(const Pipeline&pipe){
    // parse out the command items.
    if(pipe.empty()) return 0;
    const size_t n = pipe.size();
    std::vector<pid_t>pids; // for each pid that is needed to run the command.
    int previous_fd =-1;
    auto cleanup=[&pids,&previous_fd]()->int{
        if(previous_fd !=-1) ::close(previous_fd);
        for(pid_t p:pids) ::waitpid(p,nullptr,0);
        return 1;
    }; // to clean if something fails.
    for(size_t index =0;index<n;index++){
        // check the next command.
        bool next = index+1 < n; // if there is a next command.
        const Command& cmd = pipe[index];
        int pipefd[2]={-1,-1};
        if(next && ::pipe(pipefd)<0){ // if there is a next command and the next pipe cant be created.
            ::perror("pipe");
            return cleanup();
        }
        pid_t pid = ::fork(); // create the child.
        if(pid< 0){
            ::perror("fork");
            if(next){
                ::close(pipefd[0]);
                ::close(pipefd[1]);
            }
            return cleanup();
        }
        else if(pid == 0) { // child
            if(previous_fd!=-1){
                // set the stdin as this.
                if(::dup2(previous_fd,STDIN_FILENO)<0){
                    ::perror("dup2 stdin");
                    ::_exit(1);
                }
                ::close(previous_fd);
            }
            if(next){
                ::close(pipefd[0]); // close the reading end and pass to the next .
                if(::dup2(pipefd[1],STDOUT_FILENO)<0){
                    ::perror("dup2 stdout");       
                    ::_exit(1);
                }
                ::close(pipefd[1]);
            }
            // now apply the redirections.
            if(!apply_redirections(cmd.redirects)){
                // exit the entire cmd;
                ::_exit(1);
            }

            std::vector<char*> argv = GetArgs(cmd); // fetch the arguments.
            std::signal(SIGINT,SIG_DFL); // returns back tot he default .
            ::execvp(argv[0],argv.data()); 
            ::perror(argv[0]);
            ::_exit(127);
        }
        pids.push_back(pid); // push back the pid to the parent.
        if(previous_fd!=-1){
            ::close(previous_fd);
        }
        if(next){
            ::close(pipefd[1]); // if it has a next pass it as previous fd to the next one.
            previous_fd = pipefd[0];
        }
        else{
            previous_fd =-1; // else -1.
        }
    }
    int last_status = 0; // clsoe all the pids in order.
    for(size_t index =0;index<pids.size();index++){
        int status =0;
        if(::waitpid(pids[index],&status,0)>0 && index==pids.size()-1){
            if(WIFEXITED(status)){
                last_status = WEXITSTATUS(status);
            }
            else if(WIFSIGNALED(status)){
                last_status = 128+WTERMSIG(status);
                std::cerr<<strsignal(WTERMSIG(status))<<std::endl; // if there is any signal prepared.
            }
        }
    }
    return last_status;
}

std::vector<char*> GetArgs(const Command & cmd){
    std::vector<char*>argv;
    if(!cmd.argv.empty()){
        // each argv just take it as it 
        for(const std::string &s:cmd.argv){
            argv.emplace_back(const_cast<char*>(s.c_str()));
        }
    }
    argv.push_back(nullptr);
    return argv;
}