# Mini-Shell + File System Analysis Tool: Team Interface Contract

This file is the team's single source of truth. Every module is written against the
headers below **exactly as written**. If something must change, the owner of that
header changes it in a separate commit, updates this file in the same PR, and tells the team.

Spec: Sakarya Univ. SWE, System Programming Term Project 2 (deadline 22.12.2026).
Goal: a C program named `minishell` that reads commands in a loop, runs external
commands with fork/execvp/waitpid, applies `>`, `>>`, `<`, `2>`, `2>&1`, `N>` redirections
left to right with dup2() in the child, and provides built-in file system tools
(`myls`, `mydu`, link/permission commands, and the `mycat_bench` copy benchmark).
Four experiments (E1-E4) answer research questions RQ1-RQ4 and test hypotheses H1-H4.

---

## 1. Ownership (who commits what)

Each file is committed **only** by its owner, from the owner's own GitHub account.
If you find a bug in a file you don't own, open a GitHub issue and assign the owner.

| Owner | Module | Files |
|---|---|---|
| **S1** | Mini-shell + redirection (RQ1, H4, E1) | `include/shell.h`, `include/redirection.h`, `src/main.c`, `src/shell.c`, `src/redirection.c`, `tests/cases/t_shell.sh`, `tests/expected/shell_*`, `experiments/e1_redirection.sh`, `experiments/results/e1_*`, `doc/sections/s1_shell.md` |
| **S2** | Directory + inode analysis (RQ2, RQ3, H3, E2, E3) | `include/dir_manager.h`, `src/dir_manager.c`, `tests/cases/t_dir.sh`, `tests/expected/dir_*`, `experiments/gen_tree.sh`, `experiments/e2_traversal.sh`, `experiments/e3_inode.sh`, `experiments/e2_plot.py`, `experiments/results/e2_*`, `experiments/results/e3_*`, `doc/charts/e2_*`, `doc/sections/s2_dir.md` |
| **S3** (lead) | File/link operations + benchmark (RQ4, H1, H2, E4) + shared infrastructure | `include/file_ops.h`, `include/bench.h`, `src/file_ops.c`, `src/bench.c`, `tests/cases/t_fileops.sh`, `tests/expected/fileops_*`, `experiments/e4_bench.sh`, `experiments/e4_plot.py`, `experiments/results/e4_*`, `doc/charts/e4_*`, `doc/sections/s3_fileops.md`. **Shared files maintained by S3:** `Makefile`, `README.md`, `CONTRACT.md`, `.gitignore`, `tests/test_suite.sh`, `tests/lib.sh`, `experiments/env.sh`, `doc/sections/00_common.md`, `doc/build_report.sh`, `doc/Project_Report.md`, `doc/Project_Report.pdf`, `doc/test_results.txt` |

Joint work (spec section 5) is visible in the history because every student commits
their own test cases, their own experiment, their own report section, and reviews
and cross-checks another member's work (section 10).

Branches: `feature/shell` (S1), `feature/dir-inode` (S2), `feature/fileops-bench` (S3).
Later work uses short-lived branches: `test/*`, `exp/*`, `fix/*`, `doc/*`.
Every branch reaches `main` through a Pull Request that **another member** reviews and merges:
S1 reviews S2, S2 reviews S3, S3 reviews S1.

## 2. Repository layout

```
sysprog-project2/
├── Makefile  README.md  CONTRACT.md  .gitignore
├── include/  shell.h  redirection.h  dir_manager.h  file_ops.h  bench.h
├── src/      main.c  shell.c  redirection.c  dir_manager.c  file_ops.c  bench.c
├── tests/    test_suite.sh  lib.sh  cases/{t_shell.sh,t_dir.sh,t_fileops.sh}  expected/   (test data is generated inside $WORK)
├── experiments/  env.sh  gen_tree.sh  e1_redirection.sh  e2_traversal.sh  e3_inode.sh  e4_bench.sh
│                 e2_plot.py  e4_plot.py  results/*.csv *.md
└── doc/      sections/*.md  charts/*.png  build_report.sh  Project_Report.md  Project_Report.pdf  test_results.txt
```

Gitignored: `minishell`, `build/`, `*.o`, `tests/tmp/`, `experiments/work/`, any `*.bin` test
file (the 20 MiB benchmark source is generated, never committed).

## 3. Global rules (everyone)

1. C11 + POSIX only. Flags: `-std=c11 -Wall -Wextra -Wpedantic -D_XOPEN_SOURCE=700 -Iinclude`. **Zero warnings.**
2. Every system call and library call that can fail is checked. Error messages name the
   command and the path or operation: `mydu: ./a/b: opendir: Permission denied`
   (use `perror("myls: ./dir")` or `fprintf(stderr, "...: %s\n", strerror(errno))`).
3. Everything allocated with `malloc/realloc/strdup` is freed on **every** path (including error
   paths). Every `open()` gets a `close()`, every `opendir()` a `closedir()`, every `fopen()` an `fclose()`.
   Check with `make valgrind` before opening a PR. Built-ins run in forked children, so valgrind needs
   `--trace-children=yes`; "still reachable" blocks inherited from the parent at `_exit()` are expected,
   only definite/indirect/possible leaks count.
8. Print `st_ino`, `st_nlink`, `st_size`, `off_t` values with a cast: `(unsigned long long)x` and `%llu`
   (or `(long long)` and `%lld`), so the build stays warning-free on every platform.
4. Do not use `d_type` from `readdir()` (not POSIX); classify with `lstat()`.
5. Built-in commands print their normal output to **stdout** and errors to **stderr**, and return
   0 on success, 1 on a runtime error, 2 on a usage error (and print a `usage:` line).
6. No pipes, `&`, job control or variable expansion (out of scope, spec section 3).
7. Comments explain **why** (e.g. why `lstat` and not `stat`), not what.

## 4. Headers (copy exactly)

### 4.1 `include/redirection.h` (S1)

```c
#ifndef REDIRECTION_H
#define REDIRECTION_H

typedef enum {
    REDIR_OUT,     /* [N]>  path : open(path, O_WRONLY|O_CREAT|O_TRUNC, 0644), dup2 onto N (default 1) */
    REDIR_APPEND,  /* [N]>> path : open(path, O_WRONLY|O_CREAT|O_APPEND, 0644), dup2 onto N (default 1) */
    REDIR_IN,      /* [N]<  path : open(path, O_RDONLY), dup2 onto N (default 0)                         */
    REDIR_DUP      /* N>&M       : dup2(M, N), e.g. 2>&1                                                  */
} redir_type_t;

typedef struct {
    redir_type_t type;
    int          fd;         /* the descriptor being redirected, 0..9                  */
    int          target_fd;  /* REDIR_DUP only: M in N>&M; -1 otherwise                */
    char        *path;       /* file name (malloc'ed by the parser); NULL for REDIR_DUP */
} redir_t;

/* Apply redirs[0..n-1] strictly LEFT TO RIGHT. Call ONLY in the child, after fork()
 * and before execvp()/the built-in, so the shell's own descriptors never change.
 * Each temporary descriptor from open() is closed right after its dup2(), but only
 * if it differs from the target: "if (tmp != r->fd) close(tmp);" (in "3> f" open()
 * may return 3 itself). On the first failure print
 *   files:   perror("minishell: <path>")
 *   REDIR_DUP: "minishell: <N>>&<M>: <strerror>"   (path is NULL there)
 * and return -1 (the caller then does _exit(1)). Returns 0 on success. */
int redir_apply(const redir_t *redirs, int n);

#endif /* REDIRECTION_H */
```

### 4.2 `include/shell.h` (S1)

```c
#ifndef SHELL_H
#define SHELL_H

#include <stddef.h>
#include <stdio.h>
#include "redirection.h"

#define SH_MAX_ARGS    64
#define SH_MAX_REDIRS  16
#define SH_PROMPT      "minishell$ "

typedef struct {
    int     argc;
    char   *argv[SH_MAX_ARGS + 1];    /* NULL-terminated; each string malloc'ed       */
    int     nredirs;
    redir_t redirs[SH_MAX_REDIRS];    /* in the order written = order of application */
} command_t;

/* Same signature for every built-in. Returns the exit status (0, 1 or 2). */
typedef int (*builtin_fn)(int argc, char *argv[]);

/* Parse one input line.
 * Returns  1: command parsed (caller must call sh_free_command),
 *          0: empty or blank line (nothing allocated),
 *         -1: syntax error, a message is written into err (nothing left allocated).
 * Splits on blanks (space, tab, '\r', '\n'); '...' and "..." form one argument
 * (quotes removed, no escapes inside '...'); redirection operators are recognised
 * ONLY outside quotes, attached ("2>err.txt") or separate. A line with
 * redirections but no command ("> f") is a syntax error. */
int  sh_parse(const char *line, command_t *cmd, char *err, size_t errlen);
void sh_free_command(command_t *cmd);

/* Run one parsed command; see section 6. Returns its exit status
 * (128 + signal number if it was killed by a signal). Sets *should_exit for "exit". */
int  sh_execute(const command_t *cmd, int *should_exit);

/* Main loop: read lines with getline() from in until EOF or "exit".
 * Prints SH_PROMPT only if interactive. Returns the last exit status. */
int  sh_loop(FILE *in, int interactive);

#endif /* SHELL_H */
```

### 4.3 `include/dir_manager.h` (S2)

```c
#ifndef DIR_MANAGER_H
#define DIR_MANAGER_H

#include <stddef.h>

typedef struct {
    unsigned long long total_bytes;       /* sum of st_size of counted regular files  */
    long files;                           /* regular files counted                    */
    long dirs;                            /* directories visited, root included       */
    long hardlinks_skipped;               /* regular files skipped: (dev,ino) seen    */
    long symlinks_skipped;                /* symbolic links seen and NOT followed     */
    long errors;                          /* opendir/readdir/lstat failures           */
} du_result_t;

/* Built-ins (signature = builtin_fn). */
int dm_myls(int argc, char *argv[]);   /* myls [-F] [directory]   default "."      */
int dm_mydu(int argc, char *argv[]);   /* mydu [-n] [directory]   -n = no tracking */

/* Iterative traversal used by mydu. track_inodes = 1 normally, 0 for -n.
 * Directory (dev,ino) tracking is ALWAYS on (cycle safety); the root's pair is
 * inserted first. Returns -1 (after printing the error) if lstat(root) fails, the
 * root is not a directory (a symlink root is NOT followed), or opendir(root)
 * fails. Errors below the root are counted, reported and not fatal; returns 0. */
int  dm_du_compute(const char *root, int track_inodes, du_result_t *out);

/* bytes -> "512 B", "12.06 KiB", "3.50 MiB", "1.20 GiB" (1024-based, 2 decimals). */
void dm_format_size(unsigned long long bytes, char *buf, size_t len);

#endif /* DIR_MANAGER_H */
```

### 4.4 `include/file_ops.h` (S3)

```c
#ifndef FILE_OPS_H
#define FILE_OPS_H

/* Built-ins (signature = builtin_fn). */
int fo_mylink(int argc, char *argv[]);      /* mylink source target       link()     */
int fo_mysymlink(int argc, char *argv[]);   /* mysymlink target link_name symlink()  */
int fo_myreadlink(int argc, char *argv[]);  /* myreadlink link_name       readlink() */
int fo_mychmod(int argc, char *argv[]);     /* mychmod mode file          chmod(), mode in octal */
int fo_myumask(int argc, char *argv[]);     /* myumask mask [file]        umask() demo */
int fo_myunlink(int argc, char *argv[]);    /* myunlink [-k] file         unlink(); -k = open-fd demo */

#endif /* FILE_OPS_H */
```

### 4.5 `include/bench.h` (S3)

```c
#ifndef BENCH_H
#define BENCH_H

#include <stddef.h>

/* Built-in: mycat_bench [-m A|B|C|D] [-b bytes] source target
 *   no -m : run all 10 configurations, targets "<target>.A", "<target>.B128", ...,
 *           verify each against the source, print one BENCH line per configuration.
 *   -m X  : run ONE configuration into exactly "target" (used for external timing).
 *           -b is required for B and D, ignored for A and C. NO verification in
 *           this mode (prints verify=SKIP), so /usr/bin/time measures only the copy;
 *           the experiment script checks the target with cmp afterwards.
 * Full-mode target suffixes, in order: .A .B128 .B1024 .B8192 .B65536 .C
 * .D128 .D1024 .D8192 .D65536
 * Refuses (status 1) when source and target are the same file (same st_dev and
 * st_ino), before anything is unlinked. */
int bench_mycat(int argc, char *argv[]);

/* Each returns the number of bytes copied, or -1 after printing an error.
 * The target is unlink()ed first (ENOENT ignored) and re-created
 * (O_WRONLY|O_CREAT|O_TRUNC, 0644). */
long long bench_copy_sys_byte(const char *src, const char *dst);                 /* A */
long long bench_copy_sys_buf(const char *src, const char *dst, size_t bufsize);  /* B */
long long bench_copy_stdio_char(const char *src, const char *dst);               /* C */
long long bench_copy_stdio_buf(const char *src, const char *dst, size_t bufsize);/* D */

/* 1 = same size and same bytes, 0 = different, -1 = error. */
int bench_verify(const char *src, const char *dst);

#endif /* BENCH_H */
```

## 5. Command reference and exact output formats (the tests compare these)

### 5.1 Shell (S1)
- Prompt `minishell$ ` only when `isatty(STDIN_FILENO)`. Non-interactive runs (`printf '...' | ./minishell`)
  print no prompt, so test output is clean.
- Empty / blank line: no output, no error, next line.
- Syntax errors (example: `ls >`, `cat <`, `echo hi 2>&`, `> f` with no command, unclosed quote,
  more than 64 args): `minishell: syntax error: <reason>` on stderr, status 2, the loop continues.
- `cd` with no argument goes to `$HOME`; more than one argument = usage error (status 2); failure = perror, status 1.
- `exit` with no argument exits with the last status; `exit N` with N; a non-numeric argument = error, status 2, no exit.
- `fork()` failure: `perror("minishell: fork")`, status 1, the loop continues.
- The last status is kept across empty lines; a syntax error sets it to 2.
- Command not found: child prints `minishell: <cmd>: command not found`, `_exit(127)`.
  Permission denied / other exec errors: `perror("minishell: <cmd>")`, `_exit(126)`.
- Redirection open/dup2 failure: `perror("minishell: <path>")`, `_exit(1)`.
- Built-ins run **in the shell process**: `exit [status]`, `cd [dir]`.
  Built-ins run **in the child** (so redirections work on them, section 6):
  `myls mydu mylink mysymlink myreadlink mychmod myumask myunlink mycat_bench`.

### 5.2 `myls [-F] [directory]` (S2)
- One name per line, sorted with `qsort` + `strcmp` (C byte order). Names starting with `.` are
  hidden (like `ls`); this choice is stated in the report.
- With `-F`, `lstat()` decides the suffix: symlink `@`, directory `/`, regular file with any
  execute bit `*`, otherwise nothing. Without `-F`, plain names.
- Names from `readdir()` are copied with `strdup()` before the next `readdir()`, and freed.

### 5.3 `mydu [-n] [directory]` (S2), exactly 3 stdout lines
```
mydu: path=<dir> mode=<inode-tracking|no-tracking>
mydu: files=<n> dirs=<n> hardlinks_skipped=<n> symlinks_skipped=<n> errors=<n>
mydu: total=<bytes> bytes (<human>)
```
Errors go to stderr as `mydu: <path>: <operation>: <strerror>` and the walk continues.
Exit status 0 if `errors=0`, otherwise 1. If `dm_du_compute` returns -1 (bad root), only the error is
printed (no 3 lines) and the status is 1. Algorithm (spec 4.4): iterative, an explicit
stack of malloc'ed path strings; open one directory, read all entries, `closedir()`,
**then** visit the saved subdirectories, so at most one `DIR*` is open at any time.
`.` and `..` skipped; symlinks never followed; regular files tracked by `(st_dev, st_ino)`
in a dynamic array (only files with `st_nlink > 1` need to be stored); directories always tracked.

### 5.4 File operations (S3)
| Command | stdout on success |
|---|---|
| `mylink a b` | `mylink: b -> inode <ino> (links=<nlink>)` (values from `lstat(b)`) |
| `mysymlink t l` | `mysymlink: l -> t` |
| `myreadlink l` | the target only, e.g. `t` (buffer sized from `lstat` `st_size`, 256 if that is 0; NUL added) |
| `mychmod 640 f` | `mychmod: f <old> -> 0640` (old mode in 4-digit octal; mode must be 0..07777, negative or trailing garbage rejected) |
| `myumask 077 [f]` | `myumask: old=0022 new=0077 requested=0666 actual=0600 file=<f>` (creates `f`, default `umask_demo.txt`, with `O_CREAT\|O_EXCL`, mode 0666; fails with EEXIST if `f` exists, because the mask only acts at creation) |
| `myunlink f` | `myunlink: removed f` |
| `myunlink -k f` | the 5 lines below |

```
UNLINK_DEMO open fd=<n> file=<f> nlink=<st_nlink from fstat, normally 1>
UNLINK_DEMO unlink done name_exists=<no|yes>        (from stat(path): ENOENT -> no)
UNLINK_DEMO fstat nlink=<st_nlink from fstat, normally 0> size=<bytes>
UNLINK_DEMO read_after_unlink=<n> bytes
UNLINK_DEMO close done (last reference gone, kernel frees the inode)
```
All values are the real results of the calls, never hard-coded.

### 5.5 `mycat_bench` (S3)
One line per configuration, in this order: A, B128, B1024, B8192, B65536, C, D128, D1024, D8192, D65536:
```
BENCH method=<A|B|C|D> buf=<bytes|1> bytes=<copied> target=<path> verify=<OK|FAIL|SKIP>
```
(`buf=1` for A and C: both move one byte per call.)
In method C the variable that receives `fgetc()` is an `int` (so EOF is distinguishable from byte 0xFF).
Methods C and D check `ferror()` and `fflush()` before `fclose()`, and check `fclose()` itself.
Measurement covers writing into the page cache and flushing the stdio buffer, not `fsync()` to disk.

## 6. Execution model (S1, `src/shell.c`)

```
sh_loop: getline() -> sh_parse() -> sh_execute() -> sh_free_command() -> repeat; free(line) at EOF
sh_execute:
    "exit" / "cd"          -> run in the shell (no fork); their redirections are ignored (stated limitation)
    otherwise:
        fflush(NULL)                       (so the child does not inherit and repeat unflushed output)
        pid = fork()                       (-1: perror("minishell: fork"), return 1)
        child:  redir_apply(cmd->redirs, cmd->nredirs)  || _exit(1)
                built-in?  status = fn(argc, argv); fflush(NULL); _exit(status)
                else       execvp(argv[0], argv); report error; _exit(127 or 126)
        parent: waitpid(pid, &st, 0) (retry on EINTR)
                WIFEXITED -> WEXITSTATUS;  WIFSIGNALED -> 128 + WTERMSIG
```
Consequence (stated in the report): `myumask` changes the mask only inside its child, which
is enough for the demonstration and leaves the shell unchanged. `main.c` is only:
`return sh_loop(stdin, isatty(STDIN_FILENO));`

## 7. Makefile (S3)

`make` / `make all` builds `minishell` from `src/*.c` (objects in `build/`, header dependencies with `-MMD -MP`).
`make test` builds and runs `tests/test_suite.sh`. `make clean` removes `build/`, `minishell`, `tests/tmp/`
and `experiments/work/`. `make valgrind` runs a short built-in-only command script (myls, mydu, the link
commands, `mycat_bench` on a 4 KiB file, a syntax error, a redirection) in a temporary directory, twice:
1. memory pass: `valgrind --leak-check=full --show-leak-kinds=definite,indirect,possible --errors-for-leak-kinds=definite,indirect,possible --trace-children=yes --error-exitcode=1`, any `ERROR SUMMARY` above 0 fails;
2. descriptor pass: the same with `--track-fds=yes --leak-check=no`; only descriptors above 2 that a process opened
   itself and did not close fail. (Since valgrind 3.24 the ERROR SUMMARY of this pass also counts fd 1/2 of a
   redirected child, which `dup2()` opened and `_exit()` closes, so it is not used.)
Compiler `gcc`, flags section 3.

## 8. Tests (`tests/`)

`tests/test_suite.sh` (S3) creates a temporary work directory with `mktemp -d`, never touches the
user's files, never needs root, sources `tests/lib.sh`, then the three case files in order:
`cases/t_shell.sh` (S1), `cases/t_dir.sh` (S2), `cases/t_fileops.sh` (S3). It prints a PASS/FAIL/SKIP table
naming each failing scenario on stdout and exits non-zero on any failure. It writes nothing inside the repo,
except with `--save`, which also writes the table to `doc/test_results.txt` (used only by S3 when committing results).
It exports `REPO_ROOT` (absolute repo path), `MINISHELL` (absolute path) and `WORK`; case files reach expected
outputs as `"$REPO_ROOT/tests/expected/..."`.

`tests/lib.sh` API (S3), usable by every case file:
```
run_sh "<commands, one per line>"   # runs: printf '%s\n' "$1" | "$MINISHELL" in the CURRENT directory, LC_ALL=C;
                                    # sets $SH_OUT (stdout), $SH_ERR (stderr), $SH_RC (exit status);
                                    # SH_OUT/SH_ERR as with $(...): trailing newlines removed; always set (set -u safe)
check "<id>" "<description>" <command...>   # runs the command; exit 0 = PASS, else FAIL
assert_eq  "<id>" "<desc>" "<expected>" "<actual>"
assert_contains "<id>" "<desc>" "<needle>" "<haystack>"
assert_files_equal "<id>" "<desc>" <file1> <file2>
new_case_dir <name>                 # makes and cds into "$WORK/<name>" (fresh for every scenario)
skip "<id>" "<desc>" "<reason>"     # records SKIP (does not fail the suite)
```

| ID | Owner | Scenario (spec 7.1 number) |
|---|---|---|
| T01 | S1 | external command runs and the shell waits: `/bin/echo hi` prints; `sleep 1` then `date +%s` takes ≥ 1 s of wall time (1) |
| T02 | S1 | `echo test > out.txt` then `echo more >> out.txt` gives exactly 2 lines (2) |
| T03 | S1 | `cat < input.txt` prints the file (3) |
| T04a | S1 | `ls ok.txt missing.txt > out.txt 2>&1`: both messages in out.txt, nothing on the terminal (4) |
| T04b | S1 | `ls ok.txt missing.txt 2>&1 > out.txt`: only `ok.txt` in out.txt, the error on the shell's stdout (4) |
| T05 | S1 | `sh -c 'echo three >&3' 3> fd3.txt` and the same with 9 (5) |
| T11 | S1 | empty line, syntax errors (`ls >`, unclosed quote) and an unknown command: message, shell continues, status 127 |
| T12 | S1 | quoting: `echo "a  b" 'c d'` gives 2 arguments |
| T06 | S2 | `myls -F` classifies file, `dir/`, `link@`, `run.sh*`, sorted (6) |
| T07 | S2 | tree WITHOUT hard links: `mydu` = `mydu -n` = expected, `hardlinks_skipped=0`; tree WITH hard links: `mydu` = expected unique total, `mydu -n` larger by exactly the duplicates (7) |
| T13 | S2 | a symlink loop (`ln -s .. loop`) is not followed; `symlinks_skipped` counts it |
| T14 | S2 | an unreadable subdirectory (`chmod 000`) gives `errors=1` on stderr and the walk continues (SKIP when run as root) |
| T08 | S3 | `mylink`, `mysymlink`, `myreadlink` create and read links (same inode for the hard link) (8) |
| T09 | S3 | `mychmod 640` and `myumask 077` produce the expected modes (8) |
| T10 | S3 | `myunlink -k`: name gone, data still readable through the open fd (9) |
| T15 | S3 | `mycat_bench` on a small generated file: 10 targets, all `verify=OK`, `cmp` agrees; one `-m B -b 8192` run under `/usr/bin/time -f "%e %U %S" -o t.txt` leaves 3 numbers in `t.txt` (results recorded) (10) |

Never use the same file as source and target (e.g. `cat out.txt >> out.txt`) in any test (spec 7.1).

## 9. Experiments (`experiments/`, results committed as CSV + Markdown table)

Rules: each script runs in `experiments/work/` (gitignored), on the Linux file system
(WSL: under `~`, **not** `/mnt/c`), records `experiments/env.sh` output at the top of its result file,
repeats every timed measurement **3 times** after one discarded warm-up run, and reports the mean.
Timing is external: `/usr/bin/time -f "%e %U %S" ./minishell < cmdfile` (real, user, sys in seconds;
it covers the whole minishell run, including the fork of the child, which is negligible next to the copy).
Unexpected results are never deleted; they are discussed.

| Exp | Owner | Independent variable | Recorded | Hypothesis |
|---|---|---|---|---|
| E1 | S1 | redirection order, 6 command lines (`>f 2>&1`, `2>&1 >f`, `2>e >o`, `>>f 2>&1` on a file pre-seeded with one line, `2>&1` alone, `>f 2>f`) | stdout target, stderr target, file contents; same lines run in `bash` as reference; `LC_ALL=C` | H4 |
| E2 | S2 | file count (1 000, 10 000, 50 000, 100 000) at depth 5; depth (1, 10, 50, 200) at 10 000 files; plus a run with unreadable directories | real/user/sys time, files, dirs, errors | RQ2 |
| E3 | S2 | inode tracking on/off on trees of 1 000 files, depth 4, with 0, 10, 50 % hard-linked files | total with/without tracking; expected value from construction; reference = unique regular-file bytes from `find <dir> -type f -printf '%D:%i %s\n' \| sort -u \| awk '{s+=$2} END{print s+0}'` (not `du -sb`, which also counts directory sizes) | H3 |
| E4 | S3 | method A/B/C/D and buffer 128 B, 1 KiB, 8 KiB, 64 KiB on a 20 MiB random file | real/user/sys mean of 3, `cmp` result; a separate target file per configuration (`dst.A.bin`, `dst.B128.bin`, ...) | H1, H2 |

E2 resolution: `/usr/bin/time` has 0.01 s resolution, so each timed E2 run executes `mydu <tree>` 10 times in
one cmdfile and the reported time is divided by 10 (stated in the method). Trees are generated with short
directory names (`d0/d1/...`) to stay far below `PATH_MAX`.
E4 resolution: for the same reason each timed E4 run copies the file 10 times in one cmdfile (method A,
about 14 s per copy, only once), and the reported time per copy is the run's time divided by its number of copies.
E1 note: `>f 2>f` opens the file twice = two open file descriptions with separate offsets, so the two
streams overwrite each other; `>f 2>&1` uses dup2 = one shared description and offset. This is a result
to explain, not a bug.

Charts (PNG, axis labels with units): E2 time (s) vs file count and vs depth; E4 real time (s) vs buffer size
(log scale) for B and D, with A and C as reference lines, plus a stacked user/sys bar chart.

## 10. Review, cross-check and report sections

- PR reviews: S1 → S2, S2 → S3, S3 → S1 (the reviewer merges after approving).
- Results cross-check (spec "consistency checks of the results"): S1 checks S3's E4 data,
  S2 checks S1's E1 table, S3 checks S2's E2/E3 data: re-run one configuration on their own
  machine, compare, and comment on the results PR.
- Each section file `doc/sections/sN_*.md` has five marked parts, which `doc/build_report.sh`
  places into the report structure required by spec section 9:
  `<!-- PART:background -->`, `<!-- PART:design -->`, `<!-- PART:method -->`,
  `<!-- PART:results -->`, `<!-- PART:discussion -->`.
  A part runs from its marker to the next marker or the end of the file. Inside a part use `###` headings
  or none (the build script adds the numbered `##` headings).
- The whole PDF is **at most 10 pages**. Budget: each student ≤ 650 words of text plus their tables and
  charts; `00_common.md` ≤ 600 words plus the architecture diagram and the task table. Two charts of the
  same experiment are placed side by side.
- Fixed numbers (use them in the text from the start):
  Table 1 task allocation (common), Table 2 E1 results (S1), Table 3 E2 traversal (S2), Table 4 E3 inode
  effect (S2), Table 5 E4 copy times (S3), Table 6 test results (common);
  Figure 1 architecture (common), Figure 2 E2 time vs file count, Figure 3 E2 time vs depth (S2),
  Figure 4 E4 real time vs buffer size, Figure 5 E4 user/sys split (S3).
- Section 2 (technical background) mentions only calls the code really uses.
