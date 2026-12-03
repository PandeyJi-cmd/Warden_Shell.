#include "tokenizer.hpp"
#include "parser.hpp"
#include "executor.hpp"
#include "LineReader.hpp"
#include <filesystem>
#include <readline/readline.h>
int main(){
    std::signal(SIGINT, SIG_IGN);
    std::signal(SIGQUIT, SIG_IGN); //IGNORE all the signals SIGQUIT and SIGINT
    const bool interactive = isatty(STDIN_FILENO) && isatty(STDOUT_FILENO);
    rl_readline_name = "wsh";
    const auto files = interactive ? history_path() : std::filesystem::path{};
    load_history(files);
    auto reader = make_line_reader(interactive);
    const auto directory = std::filesystem::read_symlink("/proc/self/exe").parent_path();
    std::string line;
    int last_status=0;
    bool should_exit = false;
    while(!should_exit && reader->read(line)){
        
        std::vector<Token> tokens;
        std::string error;
        if(!tokenize(line,tokens,error) ){
            std::cerr<<error<<std::endl;
            continue;
        }
        if(tokens.empty()) continue;
        if(line.find('\0') == std::string::npos) remember_command(files,line); // push command into history.
        Pipeline pipe;
        if(!parse(tokens,pipe,error)){ // check if it is parsable.
            std::cerr<<"wsh: " <<error<<std::endl;
            last_status =2;
            continue;
        }
        if(!handle_builtin(pipe,last_status,should_exit) && (!should_exit)){ // check if a builtin command or exit?
            last_status = execute(pipe); // execute the command.
        }
    }
    return last_status;
}