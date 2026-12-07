# wsh + warden

A small Unix shell (`wsh`) and a standalone resource-limiting sandbox runner (`warden`), both written in C++17 for Linux.

- **`wsh`** reads commands, tokenizes and parses them into a pipeline, and runs them with `fork`/`execvp`, supporting pipes, file redirection, quoting, built-ins and persistent history.
- **`warden`** runs any command under memory, CPU-time and wall-clock limits, then prints a report of what the process used and why it died, if it did. It is a normal program, so `wsh` runs it like any other command.

## Features

### wsh

- Interactive prompt (`warden> `) via GNU Readline, with line editing and arrow-key history
- Pipelines of any length: `ls | sort | uniq -c`
- Redirection: `<` (input), `>` (truncate), `>>` (append)
- Double-quoted strings: `echo "hello   world"`
- Built-ins: `cd [dir]`, `exit [code]`, `history`
- Persistent history, capped at 1000 entries, stored in `~/.wsh_history`
  - Override the location with `WSH_HISTORY_FILE=/path/to/file`
  - Set `WSH_HISTORY_FILE=` (empty) to disable the history file
  - The history file is opened with `O_NOFOLLOW`, an ownership check and `flock`, so it is not followed through symlinks and concurrent shells don't corrupt it
- Ctrl-C at the prompt discards the current line instead of killing the shell; running children get the default SIGINT behavior
- Non-interactive mode: when stdin or stdout is not a terminal (for example `./wsh < script.txt`), it reads plain lines with no prompt and no history
- Exit status of a pipeline is the status of its last command; commands killed by a signal report `128 + signal` and print the signal description

### warden

| Short | Long        | Meaning                                              |
|-------|-------------|------------------------------------------------------|
| `-m`  | `--mem`     | Virtual memory limit in MB (`RLIMIT_AS`)             |
| `-t`  | `--cpu`     | CPU-time limit in seconds (`RLIMIT_CPU`)             |
| `-w`  | `--wall`    | Wall-clock limit in seconds                          |
| `-v`  | `--verbose` | Always print the report, even on a clean exit        |

- Memory limit uses `RLIMIT_AS`, so it caps *virtual* memory, not resident memory
- CPU limit sets a soft limit of N seconds (the process receives `SIGXCPU`) and a hard limit of N+1 seconds (`SIGKILL` if the signal is ignored)
- Wall-clock limit uses `alarm()` and kills the child's whole process group with `SIGKILL`
- Report (printed to stderr on `-v` or whenever the child is killed by a signal): exit status or signal, a best-guess reason, wall time, user and system CPU, peak memory, page faults, and the limits applied
- If the child dies from `SIGSEGV` or `SIGBUS`, warden offers to relaunch the program under `gdb`
- Exit codes follow shell convention: the child's own code, `128 + signal` if it was killed, `127` if the command was not found, `126` if it could not be executed, `2` for bad warden arguments

Values must be positive integers. Each limit has an upper bound of 1,048,576.

## Build

Requirements: Linux, a C++17 compiler (`g++` or `clang++`), and the Readline development headers.

```bash
# Debian / Ubuntu
sudo apt install build-essential libreadline-dev
```

Build the two binaries:

```bash
g++ -std=c++17 -Wall -Wextra -O2 \
    main.cpp tokenizer.cpp parser.cpp executor.cpp LineReader.cpp \
    -lreadline -o wsh

g++ -std=c++17 -Wall -Wextra -O2 warden.cpp -o warden
```

If your project has a Makefile, `make` does the same thing.

`wsh` uses `/proc/self/exe`, so it only runs on Linux.

## Usage

```text
$ ./wsh
warden> echo "hello world" | tr a-z A-Z
HELLO WORLD
warden> ls -l > files.txt
warden> sort < files.txt >> sorted.txt
warden> cd /tmp
warden> history
warden> exit
```

Running a command under warden from inside `wsh`:

```text
warden> ./warden -m 100 -t 5 -w 10 -v ./my_program
warden> ./warden -t 2 -- ./busy_loop
```

Use `--` to separate warden's options from the command if the command's own arguments start with `-`.

Example report:

```text
================ [warden report] ================
 status       : killed by signal 24 (CPU time limit exceeded)
 reason       : CPU time limit exceeded (-t)
 wall time    : 2.003 s
 user CPU     : 2.000000 s
 system CPU   : 0.000000 s
 peak memory  : 1280 KB (1.2 MB)
 page faults  : 0 major, 58 minor
 limit -t     : 2 s
=================================================
```

## Project layout

| File                              | Role                                                                     |
|-----------------------------------|--------------------------------------------------------------------------|
| `main.cpp`                        | Shell main loop: read, tokenize, parse, run built-in or execute          |
| `tokenizer.cpp/.hpp`              | Splits a line into typed tokens (`Word`, `Pipe`, `RedirIn`, `RedirOut`, `RedirAppend`), handles quotes |
| `parser.cpp/.hpp`                 | Turns tokens into a `Pipeline`: a vector of `Command` (argv plus ordered `Redirect` list) |
| `executor.cpp/.hpp`               | Built-ins, pipe wiring, redirection, `fork`/`execvp`, waiting and exit status |
| `LineReader.cpp/.hpp`             | Input abstraction: `TerminalReader` (Readline) and `SimpleReader` (non-TTY), plus history load/save |
| `warden.cpp/.hpp`                 | Standalone sandbox runner with its own `main`                            |

### How a command flows through wsh

```text
line --> tokenize() --> parse() --> handle_builtin()  --yes--> run in the shell process
                                         |
                                         no
                                         v
                                     execute(): for each command
                                       pipe() -> fork() -> dup2 pipes -> apply_redirections() -> execvp()
                                     then waitpid() on every child
```

Parse errors (empty command, redirection with no command, missing filename, trailing pipe) are reported and set the status to `2`.

## Limitations

- Only redirection of stdin (`<`) and stdout (`>`, `>>`); no `2>`, `&>` or fd duplication
- Only double quotes; no single quotes, backslash escapes, variable expansion (`$VAR`), globbing (`*.txt`), command substitution or `~` expansion
- No background jobs (`&`), job control, `&&`, `||` or `;`
- Built-ins always run in the shell process, so `cd` or `exit` inside a pipeline are not handled as built-ins
- `warden` limits virtual memory, not resident memory, so programs that map a lot of address space without using it may fail under a small `-m`
- Linux only

## Testing

Compare `wsh` against `bash` on the same input by feeding both a script of commands and diffing the output:

```bash
./wsh < tests/commands.txt > wsh.out 2>&1
bash   < tests/commands.txt > bash.out 2>&1
diff wsh.out bash.out
```

Good things to try for `warden`: an infinite loop under `-t 2`, `sleep 30` under `-w 2`, a program that allocates a large array under `-m 50`, and a null-pointer dereference to see the `gdb` prompt.
