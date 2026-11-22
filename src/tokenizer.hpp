#ifndef TOKENIZER_HPP
#define TOKENIZER_HPP
#include <vector>
#include <string>
#include <unistd.h>
#include <cassert>
#include <iostream>

enum class TokenType{ Word, Pipe, RedirIn, RedirOut, RedirAppend};
struct Token{
    std::string cmd;
    TokenType token;
};
bool tokenize(const std::string&,std::vector<Token>&,std::string&);
void print_tokens(std::vector<Token>&);
std::string to_string( TokenType);
#endif