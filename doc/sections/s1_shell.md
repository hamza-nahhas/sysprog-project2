<!-- PART:background -->
### Processes and descriptors in the mini-shell

A shell runs each external program in a new process. `fork()` copies the shell,
`execvp()` replaces the copy's program (searching `PATH`), and `waitpid()` makes the
shell wait for that exact child and collect its status: `WEXITSTATUS` for a normal
exit, `128 + WTERMSIG` for a child killed by a signal. Each process has a table of
file descriptors that point to *open file descriptions*, which hold the file offset
and flags. `open()` always creates a new description; `dup2(old, new)` makes `new`
point to the same description as `old`, so both share one offset. `O_TRUNC` empties
a file at open time, while `O_APPEND` moves the offset to the end before every write.
Changing descriptors in the child redirects the program without touching the shell.

<!-- PART:design -->
### Module 1: parser, executor and redirections

`sh_loop()` reads a line with `getline()` and prints the prompt only if `isatty()` is
true. `sh_parse()` splits the line into a `command_t`: words (quotes removed; `'...'`
and `"..."` are one argument) and up to 16 `redir_t` entries in the written order.
Operators are recognised only outside quotes and may be attached (`2>err.txt`).
Missing file names, `2>&` without a digit, multi-digit descriptors, unclosed quotes
and redirections without a command are syntax errors (status 2).

`sh_execute()` runs `cd` and `exit` in the shell (in a child they would change
only the child). Every other command follows this path:

```
fflush(NULL) -> fork() -> child:  redir_apply() -> built-in + _exit(status)
                                                -> or execvp() -> _exit(127/126)
                       -> parent: waitpid() (retry on EINTR) -> status
```

`redir_apply()` walks the list strictly left to right: it opens the file, calls
`dup2()` onto the target descriptor, and closes the temporary descriptor unless
`open()` already returned the target (`3> f`); `N>&M` is a single `dup2()`.
File built-ins (`myls`, `mydu`, ...) also run in the child, so their output can be redirected like any program.

<!-- PART:method -->
### E1: redirection order

E1 tests H4 (the order changes the targets), with bash as reference. Every line
runs `sh -c 'echo OUTPUT-LINE; echo ERR >&2'`, which writes stdout first and then
stderr, so the result does not depend on buffering. It is followed by six redirection
lists: `>f 2>&1`, `2>&1 >f`, `2>e >o`, `>>f 2>&1` on a file that already holds
`seed`, `2>&1` alone, and `>f 2>f`. `experiments/e1_redirection.sh` runs each line
once in minishell and once in bash, each in a fresh directory with `LC_ALL=C`, and
keeps the shell's own stdout and stderr. Two runs are equal only with identical
files, terminal output and exit status. The run used Ubuntu 24.04 (kernel 7.2,
arm64 VM), gcc 13.3 and btrfs. Nothing is timed, so one run per line is enough.

<!-- PART:results -->
**Table 2.** E1 results (identical for minishell and bash; `\n` = newline).

| # | Redirections | stdout went to | stderr went to | File contents after the run | Same as bash |
|--|--------|--------|--------|--------------|------|
| 1 | `>f 2>&1` | f | f | f = `OUTPUT-LINE\nERR\n` | yes |
| 2 | `2>&1 >f` | f | terminal (old stdout) | f = `OUTPUT-LINE\n` | yes |
| 3 | `2>e >o` | o | e | o = `OUTPUT-LINE\n`, e = `ERR\n` | yes |
| 4 | `>>f 2>&1` (f = `seed`) | f | f | f = `seed\nOUTPUT-LINE\nERR\n` | yes |
| 5 | `2>&1` | terminal (stdout) | terminal (stdout) | (no file) | yes |
| 6 | `>f 2>f` | f, overwritten | f | f = `ERR\nUT-LINE\n` | yes |

As Table 2 shows, all six lines give the same files, terminal output and status in both
shells. T01-T05, T11 and T12 also pass (Table 6).

<!-- PART:discussion -->
### Order matters, and so does sharing an offset

H4 is supported: lines 1 and 2 have the same operators but send stderr to different
targets, and all six lines match bash. Each step uses the descriptors as the earlier
steps left them. In line 1, fd 1 already points to `f` when `2>&1` copies it. In line 2, `2>&1` copies the terminal
first, and then fd 1 moves to `f`. Line 4 keeps `seed` because of `O_APPEND`.
Line 6 shows the difference between `dup2()` and a second `open()`. The two descriptors
have separate offsets, both starting at 0, so `ERR\n` overwrote the first four bytes of
`OUTPUT-LINE\n`. In line 1 the shared offset puts the second write after the first.

Known limitations:
- `cd` and `exit` ignore their redirections, because applying them would change the
  shell's own descriptors.
- When stdin is a regular file (`./minishell < script.txt`), a child that reads stdin
  sees nothing: stdio has already buffered the rest of the script. bash avoids this by
  seeking back.
- Only descriptors 0-9 are allowed. There are no pipes, `&` or variable expansion.
- `myumask` changes the mask only in its child.
