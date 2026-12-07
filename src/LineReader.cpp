#include "LineReader.hpp"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <iostream>
#include <readline/history.h>
#include <readline/readline.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

volatile sig_atomic_t interrupted = 0;

void interrupt_prompt(int) {
    interrupted = 1;
}

int clear_interrupted_line() {
    if (interrupted) {
        rl_replace_line("", 0);
        rl_crlf();
        rl_done = 1;
    }
    return 0;
}
class TerminalReader final : public LineReader {
public:
    bool read(std::string& line) override {
        interrupted = 0;
        struct sigaction action{};
        struct sigaction previous{};
        action.sa_handler = interrupt_prompt;
        sigemptyset(&action.sa_mask);
        sigaction(SIGINT, &action, &previous);
        rl_event_hook = clear_interrupted_line;
        rl_catch_signals = 0;
        char* input = readline("warden> "); // handles everything and reytrn line to here only.
        rl_event_hook = nullptr;
        sigaction(SIGINT, &previous, nullptr);

        if (input != nullptr) {
            line = interrupted ? "" : input;
            std::free(input);
            return true;
        }
        if (interrupted) {
            line.clear();
            return true;
        }
        std::cout << '\n';
        return false;
    }
};
// for non Terminal Mode.
class SimpleReader final : public LineReader {
public:
    bool read(std::string& line) override {
        line.clear();
        char ch = '\0';
        for (;;) {
            const auto count = ::read(STDIN_FILENO, &ch, 1);
            if (count == 0) return !line.empty();
            if (count < 0) {
                if (errno == EINTR) continue;
                std::perror("wsh: read");
                return false;
            }
            if (ch == '\n') return true;
            line += ch;
        }
    }
};

int open_history(const std::filesystem::path& path, bool append) {
    if (path.empty()) return -1;
    const int mode = append ? O_WRONLY | O_CREAT | O_APPEND : O_RDONLY;
    const int file = open(path.c_str(), mode | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600);
    if (file < 0) return -1;

    struct stat info{};
    if (fstat(file, &info) < 0 || !S_ISREG(info.st_mode) || info.st_uid != geteuid()) {
        close(file);
        return -1;
    }
    if (flock(file, append ? LOCK_EX : LOCK_SH) < 0) {
        close(file);
        return -1;
    }
    return file;
}


std::unique_ptr<LineReader> make_line_reader(bool interactive){
    if(interactive) return std::make_unique<TerminalReader>();
    return std::make_unique<SimpleReader>();
}
std::filesystem::path history_path(){
    if(const char* paths = std::getenv("WSH_HISTORY_FILE")){
        return *paths == '\0' ? std::filesystem::path{}: std::filesystem::absolute(paths);
    }
    if( const char* home =std::getenv("HOME"); home!=nullptr && *home != '\0'){
        return std::filesystem::absolute(std::filesystem::path(home)/".wsh_history");
    }
    return {};
}
void load_history(const std::filesystem::path &path){
    using_history();
    stifle_history(1000); // sets the limit on history.
    const int file = open_history(path,false);
    if(file<0) return;
    std::FILE* stream = fdopen(file,"r");
    if(stream == nullptr){
        close(file);
        return ;
    }
    char* line = nullptr;
    std::size_t capacity = 0;
    for(auto count = getline(&line,&capacity,stream);count>=0;count=getline(&line,&capacity,stream)){
        if(count >0 && line[count-1] =='\n') line[--count] = '\0';
        if(count>0) add_history(line);
    }
    std::free(line);
    std::fclose(stream);
}
void remember_command(const std::filesystem::path &path,const std::string&line){
    add_history(line.c_str()); // add to history.
    const int file = open_history(path, true);
    if (file < 0) return;
    const std::string entry = line + '\n';
    std::size_t written = 0;
    while (written < entry.size()) {
        const auto count = write(file, entry.data() + written, entry.size() - written);
        if (count > 0) {
            written += static_cast<std::size_t>(count);
        } else if (count == 0 || errno != EINTR) {
            std::perror("wsh: write history");
            break;
        }
    }
    close(file);
}
void show_history(){
    auto entries = history_list();
    if (entries == nullptr) return;
    for (int index = 0; entries[index] != nullptr; ++index) {
        std::cout << history_base + index << "  " << entries[index]->line << '\n';
    }
}