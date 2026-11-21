#include "parser.hpp"
#include "tokenizer.hpp"

bool parse(const std::vector<Token>&tokens,Pipeline& pipes,std::string &error){
    pipes.clear();
    Command cmd;
    bool error_occured = false;
    // bool have_command = false;
    bool pipe = false;
    auto push = [&cmd,&pipes,&error,&error_occured,&pipe](){
        if(cmd.argv.empty()){
            error="no arguments";
            error_occured =true;
        }
        else{
            pipes.push_back(std::move(cmd));
        }
        cmd=Command{};
        pipe=false;
    };

    size_t length = std::size(tokens);
    auto update= [&cmd,&length,&tokens,&error,&error_occured](size_t index){ // we have the index so far.
        if(cmd.argv.empty()){
            error="Redirection before command";
            error_occured = true;
        }
        else if(index+1<length && (tokens[index+1].token == TokenType::Word)){
            // get the next token.
            int fd = tokens[index].token == TokenType::RedirIn ? 0:1;
            Kind kind = (fd == 0 ) ? (Kind::Read) :  ((tokens[index].token == TokenType::RedirAppend) ? Kind::Append:Kind::Truncate);
            cmd.redirects.push_back(Redirect{fd,kind,tokens[index+1].cmd});
        }
        else{
            error="Missing Filename.";
            error_occured = true;
        }
    };

    for(size_t index = 0;index< length;index++){
        if(error_occured) return false;
        if(tokens[index].token == TokenType::Word){
            cmd.argv.push_back(tokens[index].cmd);
        }
        else if(tokens[index].token == TokenType::Pipe){
            if(cmd.argv.empty()){
                error= "empty command";
                return false;
            }
            push();
            pipe= true;
        }
        else{
            update(index);
            index+=1;
        }
   }
   if(error_occured){
    return false;
   }
   else if(!cmd.argv.empty()){
    push();
   }
   else if(pipe){
    error="Pipe error";
    error_occured=true;
   }
   else if(pipes.empty()){
    error = "No commands";
    error_occured=true;
   }
   return !error_occured;

}
std::string to_string(Kind k){
    if(k == Kind::Append) return "Append";
    else if(k==Kind::Read) return "Read";
    else return "Truncate";
}
void print_redirects(const Redirect &rdrs){
    std::cout<<"{Path :" << rdrs.path<<" "<<
    "Kind :" << to_string(rdrs.kind)<<" "<<
    "FD : " << rdrs.fd<<"}";
}
void print_commands(Pipeline &pipe){
    int i=0;
    for(Command &cmd : pipe){
        std::cout <<"cmd "<<i<<" Argv-> [";
        for(std::string &str :cmd.argv){
            std::cout<<str<<" ";
        }
        std::cout<<"]   ";
        std::cout<<"Redirects ->[ ";
        for(Redirect &rdrs : cmd.redirects){
            print_redirects(rdrs);
        }
        std::cout<<" ]" <<std::endl;
        i++;
    }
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