#include "tokenizer.hpp"
#include "parser.hpp"
#include "executor.hpp"
int main(){
    std::signal(SIGINT,SIG_IGN);
    std::string line;
    int last_status=0;
    bool should_exit = false;
    while(!should_exit){
        if(isatty(STDIN_FILENO)){
            std::cout<<"warden>"<<std::flush; // only print if we are using a terminal.
        }
        if(std::getline(std::cin,line)){
            if(line.empty()) continue; // if empty continue;
            std::vector<Token> tokens;
            std::string error;
            if(!tokenize(line,tokens,error) ){
                std::cerr<<error<<std::endl;
                continue;
            }
            if(tokens.empty()) continue;
            Pipeline pipe;
            if(!parse(tokens,pipe,error)){
                std::cerr<<error<<std::endl;
                continue;
            }
            if(!handle_builtin(pipe,last_status,should_exit) && (!should_exit)){
                last_status = execute(pipe);
            }
        }
        else{
            break;
        }
    }
    return last_status;
}