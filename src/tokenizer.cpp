#include "tokenizer.hpp"


bool tokenize(const std::string& line,std::vector<Token>&tokens,std::string &error){
    std::string word;
    TokenType token=TokenType::Word;
    bool have_token = false;
    bool in_quotes = false;

    // create a flush function to maintain DRY.

    auto flush = [&word,&token,&tokens,&have_token](){
        if(!word.empty() || (have_token)){
            tokens.emplace_back(std::move(word),std::move(token));
        }
        have_token =false;
        word.clear();
    };

    size_t line_size = std::size(line);
    for(size_t i=0;i<line_size;i++){
        if(in_quotes){
            if(line[i]=='"'){
                in_quotes = false;
            }
            else word+=line[i];
        }
        else if(line[i] == ' ' || line[i]=='\t') {
            flush();
        }
        else if(line[i]=='|' || line[i]=='<'){
                flush();
                word = std::string(1,line[i]);
                token = line[i]=='|' ? TokenType::Pipe : TokenType::RedirIn;
                have_token=true;
                flush();
            }
        else if(line[i]=='>'){
            if(i+1<line_size && line[i+1]=='>'){
                flush();
                word=">>";
                token = TokenType::RedirAppend;
                have_token=true;
                flush();
                i++;
            }
            else{
                flush();
                word = ">";
                token=TokenType::RedirOut;
                have_token =true;
                flush();
            }
        }
        else{
            if(line[i]=='"'){
                in_quotes = true;
                have_token=true;
            }
            else word+=line[i];
            token = TokenType::Word;
        }
    }
    flush();
    if(in_quotes){
        error= "unterminated quotes";
        return false;
    }
    return true;

}

std::string to_string(const TokenType token){
    if(token == TokenType::RedirAppend ){
        return "RedirAppend";
    }
    else if(token == TokenType::Pipe){
        return "Pipe";
    }
    else if(token == TokenType::RedirIn){
        return "RedirIn";
    }
    else if(token == TokenType::RedirOut){
        return "RedirOut";
    }
    else{
        return "Word";
    }
}
void print_tokens(std::vector<Token>& tokens){
    for(const Token &token:tokens){
        std::cout<<"[" <<token.cmd <<" - " << (to_string(token.token)) <<"] ";
    }
    std::cout<<std::endl;
    fflush(stdout);
}