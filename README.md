# sysprog-project2: Mini-Shell and File System Analysis Tool

Term Project 2 for System Programming (Sakarya University, Software Engineering, 2026-2027).
`minishell` is a small command interpreter written in C on Linux/POSIX. It runs external
commands with `fork()`, `execvp()` and `waitpid()`, applies the redirection operators
`>`, `>>`, `<`, `2>`, `2>&1` and `N>` from left to right with `dup2()`, and adds built-in
tools for inspecting the file system: a directory lister (`myls -F`), a recursive size
analyser with hard-link tracking (`mydu`), link and permission commands, and a copy
benchmark comparing system-call and stdio I/O (`mycat_bench`).

## Team

| Student | Module | Name | GitHub |
|---|---|---|---|
| Student 1 | Mini-shell and redirection | <NAME> | <GITHUB_USERNAME> |
| Student 2 | Directory and inode analysis | <NAME> | <GITHUB_USERNAME> |
| Student 3 | File operations and benchmark | Hamza Nahhas | hamza-nahhas |

## Build and run

Requirements: Linux (or WSL Ubuntu), `gcc`, `make`.

```bash
make            # builds ./minishell
./minishell     # interactive prompt; Ctrl+D or "exit" to quit
make clean      # removes build products
```

The interfaces between the modules are described in [CONTRACT.md](CONTRACT.md).

Status: in development.
