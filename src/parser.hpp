#include "tokenizer.hpp"
#ifndef PARSER
#define PARSER
enum class Kind {Read , Truncate, Append};
struct Redirect{
    int fd;
    Kind kind;
    std::string path;
};



struct Command{
    std::vector<std::string> argv ;
    std::vector<Redirect> redirects;
};


using Pipeline = std::vector<Command>;
std::string to_string(Kind k);
bool parse(const std::vector<Token>&tokens,Pipeline& pipes,std::string &error);
std::vector<char*> GetArgs(const Command&cmd);

void print_redirects(const Redirect &rdrs);
void print_commands(Pipeline&);

#endif
