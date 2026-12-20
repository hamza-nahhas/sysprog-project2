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
| Student 1 | Mini-shell and redirection (`shell.c`, `redirection.c`, `main.c`), E1 | Obada Smaisem | USM279 |
| Student 2 | Directory and inode analysis (`dir_manager.c`), E2, E3 | Ahmet Oğan | AhmtOgn |
| Student 3 | File operations and benchmark (`file_ops.c`, `bench.c`), E4, Makefile, tests | Hamza Nahhas | hamza-nahhas |

The interfaces between the modules (headers, output formats, test IDs) are fixed in
[CONTRACT.md](CONTRACT.md).

## Requirements

- Linux, or WSL 2 with Ubuntu (tested on Ubuntu 24.04, gcc 13)
- `gcc` and `make`
- Optional:
  - `valgrind` for `make valgrind`.
  - GNU `time` (`/usr/bin/time`) for the experiments and the timed part of test T15.
  - `python3` with `python3-matplotlib` for the charts.

```bash
sudo apt install build-essential valgrind time python3-matplotlib
```

## Build

```bash
make            # or: make all  -> builds ./minishell (objects in build/)
make clean      # removes build/, minishell, tests/tmp/ and experiments/work/
```

The build uses `-std=c11 -Wall -Wextra -Wpedantic -D_XOPEN_SOURCE=700` and produces no warnings.

## Run

Interactive. The prompt `minishell$ ` is shown only when stdin is a terminal; quit with `exit` or Ctrl+D:

```bash
./minishell
minishell$ ls -l
minishell$ exit
```

Non-interactive. Commands are read one per line and no prompt is printed:

```bash
printf 'echo hello\nmyls -F\n' | ./minishell
./minishell < commands.txt
```

The exit status of `minishell` is the status of the last command (or the argument of `exit`).

## Supported commands

Any external program found in `PATH` (or given with a path) runs in a child process. The shell
waits for it before reading the next line.

Built-ins that run **in the shell process** (their redirections are ignored, see limitations):

| Command | Meaning |
|---|---|
| `cd [dir]` | change directory (no argument: `$HOME`) |
| `exit [status]` | leave the shell (no argument: status of the last command) |

Built-ins that run **in a forked child**, so their output can be redirected like that of any program:

| Command | Example | Output |
|---|---|---|
| `myls [-F] [dir]` | `myls -F src` | sorted names; with `-F`: `dir/`, `link@`, `run.sh*` (decided by `lstat`) |
| `mydu [-n] [dir]` | `mydu .` | files, dirs, skipped hard links and symlinks, errors, total size; `-n` turns hard-link tracking off |
| `mylink a b` | `mylink a.txt b.txt` | `mylink: b.txt -> inode 1234 (links=2)` |
| `mysymlink t l` | `mysymlink a.txt l` | `mysymlink: l -> a.txt` |
| `myreadlink l` | `myreadlink l` | `a.txt` |
| `mychmod mode f` | `mychmod 640 f.txt` | `mychmod: f.txt 0644 -> 0640` |
| `myumask mask [f]` | `myumask 077 new.txt` | creates `new.txt` with mode 0666 under the mask: `... requested=0666 actual=0600 ...` |
| `myunlink f` | `myunlink b.txt` | `myunlink: removed b.txt` |
| `myunlink -k f` | `myunlink -k data.txt` | 5 `UNLINK_DEMO` lines: the name is gone but the data is still readable through the open descriptor |
| `mycat_bench src dst` | `mycat_bench big.bin dst` | copies with all 10 configurations (`dst.A`, `dst.B128`, ... `dst.D65536`), checks each copy, one `BENCH` line per configuration |
| `mycat_bench -m M [-b N] src dst` | `mycat_bench -m B -b 8192 big.bin one.bin` | one copy with method `M`, no check (used by the timed experiment) |

Benchmark methods:
- A: `read()`/`write()`, 1 byte per call.
- B: `read()`/`write()` with an N-byte buffer.
- C: `fgetc()`/`fputc()`.
- D: `fread()`/`fwrite()` with an N-byte buffer.

Built-ins return 0 on success, 1 on a runtime error and 2 on a usage error (usually with a
`usage:` line).

## Redirection

Operators may be attached to the word (`2>err.txt`) or separated by blanks. A digit is a
descriptor number only at the start of a word and directly before `>` or `<` (`echo a2>f`
writes `a2` into `f`). Operators
inside quotes are plain text. Redirections are applied **from left to right** in the child, before
`execvp()` or the built-in runs:

```bash
echo test > out.txt              # stdout to out.txt (truncate)
echo more >> out.txt             # stdout appended
cat < input.txt                  # stdin from input.txt
ls missing 2> err.txt            # stderr to err.txt
sh -c 'echo three >&3' 3> fd3.txt   # any descriptor 0-9
myls -F > listing.txt            # built-ins can be redirected too
```

The order matters:

```bash
ls ok.txt missing.txt > out.txt 2>&1   # fd 1 -> out.txt, then fd 2 = copy of fd 1:
                                       # both messages in out.txt, nothing on the terminal
ls ok.txt missing.txt 2>&1 > out.txt   # fd 2 = copy of the OLD fd 1 (terminal), then fd 1 -> out.txt:
                                       # only "ok.txt" in out.txt, the error on the terminal
```

`> f 2>&1` makes both descriptors share one open file description (one offset), while
`> f 2> f` opens the file twice (two offsets), so the two streams overwrite each other (experiment E1).

Errors: a missing file name, an unclosed quote, a descriptor above 9, more than 64 words
(command plus arguments), more than 16 redirections or a redirection without a command is a
`minishell: syntax error: ...` (status 2). An unknown command gives status 127, a file that
cannot be executed 126, a failed redirection (`open()` or `dup2()`) 1. The
shell always continues with the next line.

## Tests

```bash
make test        # builds, then runs tests/test_suite.sh
make valgrind    # runs a built-in-only script under valgrind (needs valgrind)
```

`tests/test_suite.sh` creates a temporary directory with `mktemp -d`, so it never touches your files
and never needs root. It runs the case files `tests/cases/t_shell.sh`, `t_dir.sh` and
`t_fileops.sh`, prints a PASS/FAIL/SKIP table naming every scenario, and exits non-zero if
anything fails. The expected outputs are in `tests/expected/`. The current result is in
[doc/test_results.txt](doc/test_results.txt).

| ID | What is checked |
|---|---|
| T01 | external commands run and the shell waits; exit status, 128+signal |
| T02 | `>` truncates, `>>` appends, attached operators |
| T03 | `<` input redirection; a missing input file is reported and the shell continues |
| T04a / T04b | `> out 2>&1` versus `2>&1 > out` (compared with bash) |
| T05 | descriptors other than 0-2 (`3>`, `9>`), a bad `N>&M` |
| T06 | `myls -F` classification and sorting |
| T07 | `mydu` with and without hard links, tracking on and off |
| T08 | `mylink`, `mysymlink`, `myreadlink` |
| T09 | `mychmod` and `myumask` modes, invalid modes |
| T10 | `myunlink -k`: data readable after the name is gone |
| T11 | blank lines, syntax errors, unknown commands, `cd`, `exit` |
| T12 | quoting |
| T13 | a symlink loop is not followed |
| T14 | an unreadable directory is counted as an error and the walk continues (SKIP as root) |
| T15 | `mycat_bench`: 10 verified copies, `cmp` agrees, refusal of source = target, a timed run |

`make valgrind` runs the same script twice:
- The first pass counts memory errors and definite, indirect and possible leaks.
- The second pass, with `--track-fds=yes`, counts descriptors above 2 that a process opened itself
  and did not close.

Both passes must be clean (checked with valgrind 3.22 and 3.26).

## Experiments

The scripts are in `experiments/` and write their results to `experiments/results/` (CSV and a
Markdown table). Each script records the environment (`experiments/env.sh`), works in
`experiments/work/` and repeats every timed measurement 3 times after one warm-up run. On WSL,
run them from the Linux file system (e.g. under `~`), not from `/mnt/c`.

```bash
make
bash experiments/e1_redirection.sh   # E1: redirection order, compared with bash
bash experiments/e2_traversal.sh     # E2: mydu time vs file count and depth
bash experiments/e3_inode.sh         # E3: totals with inode tracking on/off vs hard-link share
bash experiments/e4_bench.sh         # E4: copy time by method and buffer size (20 MiB file)
python3 experiments/e2_plot.py       # charts into doc/charts/
python3 experiments/e4_plot.py
```

## Known limitations

- No pipes (`|`), background jobs (`&`), job control, variable expansion, globbing or `<<`
  (outside the project scope).
- Redirections on `cd` and `exit` are ignored: they run in the shell process, and redirecting them
  would change the shell's own descriptors.
- `myumask` changes the mask only in its child process, so the shell's own mask is unchanged for
  the next command.
- Descriptor numbers in redirections are limited to 0-9; at most 64 words and 16 redirections
  per line.
- When stdin is not a terminal (`./minishell < script.txt` or a pipe), stdio has already buffered
  the rest of the script, so an external command that reads stdin may find nothing left.
- `myls` hides names starting with `.`, like `ls` without `-a`.
- `mycat_bench` measures copying into the page cache (no `fsync()`).

## Report

The technical report is [doc/Project_Report.pdf](doc/Project_Report.pdf) (built from
`doc/sections/*.md` with `doc/build_report.sh`).
