---
title: "Custom Mini-Shell and File System Analysis Tool"
subtitle: "System Programming, Term Project 2 (2026-2027), Sakarya University, Software Engineering"
lang: en
---

| Student | Number | GitHub | Module |
|---|---|---|---|
| Obada Smaisem | B221202558 | USM279 | mini-shell and redirection (S1) |
| Ahmet Oğan | B231202030 | AhmtOgn | directory and inode analysis (S2) |
| Hamza Nahhas | B231202552 | hamza-nahhas | file operations and benchmark (S3) |

Repository: <https://github.com/hamza-nahhas/sysprog-project2>

## 1 Problem definition and objective

The aim of the project is a small Linux command interpreter in C that combines the main topics of the course:
- process creation and waiting;
- file descriptors and redirection;
- directory traversal with file metadata;
- links and permissions;
- the cost of system calls compared with buffered library I/O.

`minishell` runs external programs and eleven built-in commands (nine file tools plus `cd` and `exit`), and applies `>`, `>>`, `<`, `2>`, `2>&1` and `N>` from left to right. Four experiments (E1–E4) answer the research questions RQ1–RQ4 and test the hypotheses H1–H4 with experimental results.


## 2 Technical background

### 2.1 Processes and descriptors in the mini-shell

A shell runs each external program in a new process. `fork()` copies the shell,
`execvp()` replaces the copy's program (searching `PATH`), and `waitpid()` makes the
shell wait for that exact child and collect its status: `WEXITSTATUS` for a normal
exit, `128 + WTERMSIG` for a child killed by a signal. Each process has a table of
file descriptors that point to *open file descriptions*, which hold the file offset
and flags. `open()` always creates a new description; `dup2(old, new)` makes `new`
point to the same description as `old`, so both share one offset. `O_TRUNC` empties
a file at open time, while `O_APPEND` moves the offset to the end before every write.
Changing descriptors in the child redirects the program without touching the shell.

### 2.2 Directory entries, inodes and links

A directory maps names to inode numbers. The inode holds the metadata (type, size, link count) and leads to the data, but not the name. A hard link is a second name for the same inode, so `st_nlink` grows. A symbolic link has its own inode that holds a path. `stat()` follows it to the target, while `lstat()` describes the link itself. Inode numbers are unique only inside one file system, so a file is identified by the pair `(st_dev, st_ino)`. `st_size` is the logical length; the allocated disk blocks can take more or less space.

### 2.3 File descriptors, stdio and links

A file descriptor is the kernel's handle; every `read()`/`write()` on it is a system call. A `FILE*` adds a user-space buffer: `fgetc()`, `fputc()`, `fread()` and `fwrite()` refill or flush it when needed; glibc bypasses it for requests at least as large as the buffer. `link()` adds a second name for an inode (link count +1). `symlink()` makes a new inode holding a path, which `readlink()` returns. `umask()` removes bits only from files created later. `unlink()` removes a name; the inode is freed when its link count is 0 and no descriptor is open.

## 3 System architecture

The program has three modules behind fixed headers (`CONTRACT.md`), so each student could build and test their part alone. Figure 1 shows how a command line flows through them.

**Figure 1.** Architecture and data flow.

```
main.c --> sh_loop(): getline() --> sh_parse() --> command_t {argv[], redirs[]}
                                                        |
                                           sh_execute() +--> cd / exit: run in the shell
                                                        |
                                          fflush(NULL); fork()
                                           |                 |
             parent: waitpid() -> status <-+                 v
                                                child: redir_apply()
                                                (open + dup2, in order)
                                                             |
                          +----------------------------------+----------------------+
                          v                                  v                      v
               dir_manager.c (S2)               file_ops.c / bench.c (S3)       execvp():
               myls, mydu                       mylink ... myunlink,            external
                          |                     mycat_bench                     program
                          |                                  |
                          +--> fflush(NULL); _exit(status) <-+
```

The parser produces a `command_t`: the arguments, plus the redirections in their written order. Only the child applies the redirections and then runs a built-in or `execvp()`, so the shell's own descriptors never change. Running built-ins in the child lets their output be redirected like that of any program. The price is that `myumask` affects only its child. Table 1 shows who built each module and ran each experiment.

Table: **Table 1.** Task allocation.

| Student | Module and files | Research question / experiment |
|---|---|---|
| Obada Smaisem (S1) | mini-shell and redirection: `shell.c`, `redirection.c`, `main.c` | RQ1, H4 / E1 |
| Ahmet Oğan (S2) | directory and inode analysis: `dir_manager.c` | RQ2, RQ3, H3 / E2, E3 |
| Hamza Nahhas (S3) | file operations and benchmark: `file_ops.c`, `bench.c`; Makefile, test framework | RQ4, H1, H2 / E4 |

Integration, the README, the shared test data, the cross-checks of results and this report were joint work. Each pull request was reviewed by another member before it was merged.


## 4 Design decisions

### 4.1 Module 1: parser, executor and redirections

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

### 4.2 Module 2: myls and mydu

`myls` copies each name with `strdup()`, because `readdir()` may reuse its buffer. It sorts with `qsort()` and `strcmp()` (C byte order) and hides names that start with `.`. With `-F`, `lstat()` selects `/`, `@` or `*`.

`mydu` walks the tree iteratively:
- **One open `DIR*`.** It reads a directory to the end, pushes the subdirectory paths on a stack, closes the directory, and only then opens the next path. So depth is not limited by descriptors or by the call stack.
- **Two inode sets.** Directories are always stored as `(st_dev, st_ino)`, so no directory is read twice. Regular files are stored only if `st_nlink > 1` (a single name cannot appear twice). `-n` turns off the file set.
- **Symbolic links** are counted but never followed.
- **Errors** name the path and the operation, and the walk continues. An unreadable directory counts in both `dirs` and `errors`.
- **Memory.** Names, paths and sets are growing arrays, freed on every exit path.

### 4.3 Module 3: file operations and the copy benchmark

Every command prints the real results of its calls:
- `mylink` reports inode and link count from `lstat()`.
- `myreadlink` sizes its buffer from `st_size` and grows it if needed.
- `mychmod` parses with `strtol(..., 8)` and rejects garbage and values above 07777 (status 2).
- `myumask` runs in the child: it sets the mask, creates the file (`O_CREAT|O_EXCL`, 0666), reads the mode back with `fstat()` and restores the old mask.
- `myunlink -k` unlinks an open regular file, shows `nlink=0` and still reads every byte.

`mycat_bench` copies in four ways:
- **A:** `read()`/`write()`, 1 byte per call.
- **B:** `read()`/`write()` with N bytes; a loop handles short writes.
- **C:** `fgetc()`/`fputc()`, into an `int` so EOF differs from 0xFF.
- **D:** `fread()`/`fwrite()` with N bytes.

C and D check `ferror()`, `fflush()` and `fclose()`. Each configuration re-creates its target after opening the source; the source's own inode is refused as target. The timed mode (`-m`) skips the built-in check; `cmp` verifies those copies. Copies go into the page cache (no `fsync()`).

## 5 Experimental method

The experiments answer the four research questions of the specification and test its four hypotheses. Each hypothesis is judged supported, partially supported or rejected in Section 7.
- **RQ1 (E1):** how does the order of redirections affect the targets of stdout and stderr? **H4:** `cmd > f 2>&1` and `cmd 2>&1 > f` send the output to different targets, because redirections are applied from left to right.
- **RQ2 (E2):** how does traversal change as the number of files and the depth grow?
- **RQ3 (E3):** how far is the total size off when hard links are not tracked? **H3:** without tracking, a file with several names is counted more than once.
- **RQ4 (E4):** how do copies with system calls and with the C library differ in speed? **H1:** 1-byte `read()`/`write()` is slower than buffered `read()`/`write()`. **H2:** a larger buffer helps at first, but not at the same rate for every size.


### 5.0 Environment

Every result file in `experiments/results/` starts with the output of `experiments/env.sh`: date, kernel, distribution, CPU, cores, RAM, file system and gcc version. Within one experiment, all runs used the same machine and the same file system.

- **E1:** an Ubuntu 24.04.5 VM (kernel 7.2, arm64, 7 cores, 3.9 GiB RAM, btrfs, gcc 13.3). It needs no timing.
- **E2/E3:** the environment is given in Section 5.2.
- **E4:** WSL 2 with Ubuntu 24.04.3 (kernel 5.15) on an Intel Core Ultra 5 125H, 18 logical cores, 7.5 GiB RAM, ext4, gcc 13.3.
- **Timing:** all timed runs use `/usr/bin/time -f "%e %U %S"` around one `minishell` run, after one discarded warm-up run, with 3 repetitions.
- **Location:** on WSL, the experiments ran on the Linux file system, not on `/mnt/c`.

### 5.1 E1: redirection order

E1 tests H4 (the order changes the targets), with bash as reference. Every line
runs `sh -c 'echo OUTPUT-LINE; echo ERR >&2'`, which writes stdout first and then
stderr, so the result does not depend on buffering. It is followed by six redirection
lists: `>f 2>&1`, `2>&1 >f`, `2>e >o`, `>>f 2>&1` on a file that already holds
`seed`, `2>&1` alone, and `>f 2>f`. `experiments/e1_redirection.sh` runs each line
once in minishell and once in bash, each in a fresh directory with `LC_ALL=C`, and
keeps the shell's own stdout and stderr. Two runs are equal only with identical
files, terminal output and exit status. The run used Ubuntu 24.04 (kernel 7.2,
arm64 VM), gcc 13.3 and btrfs. Nothing is timed, so one run per line is enough.

### 5.2 E2 and E3: traversal and inode tracking

Both ran on WSL 2 with Ubuntu 26.04 (kernel 6.18), an AMD Ryzen 5 5600H (12 logical cores), 15.3 GiB RAM, ext4 and gcc 15.2. `experiments/gen_tree.sh` builds a chain of nested directories with the files spread evenly over the levels. File *i* has 100 + (37*i* mod 1900) bytes, so the correct totals are known.

- **E2 (RQ2)** varies the number of files (1 000 to 100 000, depth 5) and the depth (1 to 200, 10 000 files). One more tree has three `chmod 000` directories. Each of the 3 runs (after one warm-up) walks the tree 10 times and is divided by 10, because `/usr/bin/time` resolves only 0.01 s.
- **E3 (RQ3, H3)** uses 1 000 files at depth 4, of which 0, 10 or 50 % have a second hard link. `mydu` and `mydu -n` are compared with the generator's totals and with the unique inodes found by `find`.

### 5.3 E4: copy performance

E4 (RQ4, H1, H2) varies the method (A–D) and the buffer size (128 B, 1 KiB, 8 KiB, 64 KiB for B and D) and records real, user and sys time plus `cmp`. Constant: one 20 MiB random file, one machine (Section 5.0). `experiments/e4_bench.sh` makes one warm-up run, then 3 timed runs. `/usr/bin/time` resolves 0.01 s, so each run copies 10 times and divides by 10 (A: once). The time covers the whole copy, including the writes and the stdio flush in `fclose()`, but no `fsync()`. After the warm-up the source is in the page cache, so disk speed is not measured.

## 6 Results

### 6.1 E1: redirection order

Table: **Table 2.** E1 results (identical for minishell and bash; `\n` = newline).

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

### 6.2 E2 and E3: traversal and inode tracking

Table: **Table 3.** E2 time per walk in seconds (mean of 3 runs). Files, directories, errors and bytes were correct in every walk.

| Files | Depth | Dirs | Errors | Real (min–max) | User | Sys | µs per file |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 000 | 5 | 6 | 0 | 0.004 (0.004–0.004) | 0.001 | 0.003 | 4.00 |
| 10 000 | 5 | 6 | 0 | 0.030 (0.028–0.032) | 0.002 | 0.027 | 2.97 |
| 50 000 | 5 | 6 | 0 | 0.144 (0.140–0.147) | 0.014 | 0.130 | 2.89 |
| 100 000 | 5 | 6 | 0 | 0.306 (0.303–0.310) | 0.031 | 0.275 | 3.06 |
| 10 000 | 1 | 2 | 0 | 0.026 (0.026–0.027) | 0.003 | 0.023 | 2.63 |
| 10 000 | 10 | 11 | 0 | 0.032 (0.030–0.033) | 0.005 | 0.027 | 3.17 |
| 10 000 | 50 | 51 | 0 | 0.047 (0.047–0.047) | 0.003 | 0.044 | 4.70 |
| 10 000 | 200 | 201 | 0 | 0.113 (0.112–0.114) | 0.003 | 0.109 | 11.27 |
| 1 000 | 5 | 9 | 3 | 0.003 (0.003–0.003) | 0.001 | 0.001 | 3.00 |

![E2 time vs number of files](charts/e2_time_vs_files.png){width=49%} ![E2 time vs depth](charts/e2_time_vs_depth.png){width=49%}

**Figure 2.** E2 time per walk vs number of files. **Figure 3.** E2 time per walk vs depth.

Table: **Table 4.** E3 totals in bytes (1 000 files).

| Files with 2nd link | Expected = `find` | `mydu` | `mydu -n` | Difference | Inflation |
|---:|---:|---:|---:|---:|---:|
| 0 % | 1 036 900 | 1 036 900 | 1 036 900 | 0 | 0.00 % |
| 10 % | 1 036 900 | 1 036 900 | 1 141 800 | 104 900 | 10.12 % |
| 50 % | 1 036 900 | 1 036 900 | 1 557 500 | 520 600 | 50.21 % |

### 6.3 E4: copy performance

Table: **Table 5.** E4 seconds per copy of the 20 MiB file (real per run, means of 3 runs; the final copy of all 30 runs identical by `cmp`).

| Method / buffer | Run 1 | Run 2 | Run 3 | Mean real | Mean user | Mean sys |
|---|---:|---:|---:|---:|---:|---:|
| A read/write, 1 B | 13.970 | 14.150 | 14.230 | 14.117 | 1.367 | 12.740 |
| B read/write, 128 B | 0.118 | 0.120 | 0.118 | 0.119 | 0.012 | 0.103 |
| B read/write, 1 KiB | 0.024 | 0.024 | 0.023 | 0.024 | 0.001 | 0.020 |
| B read/write, 8 KiB | 0.013 | 0.012 | 0.012 | 0.012 | 0.000 | 0.010 |
| B read/write, 64 KiB | 0.011 | 0.011 | 0.012 | 0.011 | 0.000 | 0.010 |
| C fgetc/fputc | 0.079 | 0.077 | 0.076 | 0.077 | 0.060 | 0.015 |
| D fread/fwrite, 128 B | 0.016 | 0.016 | 0.016 | 0.016 | 0.004 | 0.011 |
| D fread/fwrite, 1 KiB | 0.014 | 0.013 | 0.014 | 0.014 | 0.001 | 0.011 |
| D fread/fwrite, 8 KiB | 0.013 | 0.013 | 0.013 | 0.013 | 0.000 | 0.011 |
| D fread/fwrite, 64 KiB | 0.011 | 0.011 | 0.013 | 0.012 | 0.000 | 0.010 |

![E4 real time vs buffer size](charts/e4_real_vs_buffer.png){width=49%} ![E4 user/sys split](charts/e4_user_sys.png){width=49%}

**Figure 4.** E4 real time per copy vs buffer size (log scales); A and C as reference lines. **Figure 5.** E4 mean user and sys time per copy; A has its own scale.

### 6.4 Tests

`make test` runs `tests/test_suite.sh`. It creates a temporary directory with `mktemp -d`, sources the three case files, and compares the shell's stdout, stderr, exit status and the files it leaves with expected values. It prints a PASS/FAIL/SKIP table and exits non-zero on any failure. `make valgrind` runs a built-in script twice under valgrind: once for memory errors and leaks, and once for descriptors left open. It was clean on valgrind 3.22 and 3.26.

Table: **Table 6.** Test results on the merged `main` (`doc/test_results.txt`).

| Owner | Test IDs | Checks | PASS | FAIL |
|---|---|---:|---:|---:|
| S1 shell | T01–T03, T04a/b, T05, T11, T12 | 43 | 43 | 0 |
| S2 directories | T06, T07, T13, T14 | 18 | 18 | 0 |
| S3 file operations | T08–T10, T15 | 28 | 28 | 0 |
| **Total** | 16 test IDs | **89** | **89** | **0** |

## 7 Discussion

### 7.1 Order matters, and so does sharing an offset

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

### 7.2 File count, depth and double counting

- **Time grows linearly with the number of files** (Figure 2): 10 times more files (10 000 to 100 000) took 10.3 times as long, about 3 µs per file. Each file costs one `lstat()`; system time was 90 % of the total at 100 000 files.
- **Depth costs extra for the same files** (Figure 3). Depth 200 took 4.3 times as long as depth 1. The likely cause is path length: `mydu` passes the whole path to `lstat()`, and the kernel resolves it one component at a time. In the deepest tree a file is about 100 levels deep on average. The 97 % share of system time fits this.
- **H3 is supported.** Without tracking, the total was 10.12 % and 50.21 % too large, exactly the size of the extra names. With tracking it equalled the expected value in all three trees.

Limits:
- The sets use a linear search, O(n) per lookup. E2 has no hard links and few directories, so it does not show this cost.
- The warm-up fills the kernel caches, so disk access is not measured.
- At 1 000 files, one clock step is 0.001 s per walk, so the tree with errors was not measurably faster.
- `mydu` reports logical size, not disk usage.

### 7.3 Buffers decide the cost

- **H1 is supported** (Table 5). A took 14.117 s, B with 8 KiB 0.0123 s: about 1145 times faster (B with 128 B: 119 times). A makes about 41.9 million system calls, roughly 0.34 µs each. Sys time is 12.74 s of its 14.12 s (Figure 5).
- **H2 is supported.** In B, 128 B to 1 KiB gave a factor of 5.0, 1 KiB to 8 KiB 1.9, but 8 KiB to 64 KiB only 1.09 (Figure 4). At 8 KiB only 2 560 calls per direction remain. The remaining cost, copying 20 MiB between page cache and user memory, does not depend on the buffer.
- **C is per character but fast.** C was 183 times faster than A. stdio's 4 096-byte buffer (`st_blksize`) leaves only about 5 120 reads and 5 120 writes. The cost moves to user time (Figure 5): 0.060 of 0.077 s, two library calls per byte.
- **D hardly depends on its buffer** (0.016 to 0.012 s). stdio gathers small requests into its 4 KiB buffer (D with 128 B was 7.4 times faster than B with 128 B) and passes 8 and 64 KiB requests straight to the kernel, so D then matches B.

Limits:
- A user time of 0.000 means below the resolution (1 ms per copy).
- Runs varied by 1.8 % for A and 3.9 % (0.003 s) for C; for the fastest configurations the 0.001–0.002 s spread is at the resolution.
- One machine, under WSL 2, whose virtualised kernel may make system calls dearer. S1's cross-check (arm64, btrfs) also gave identical copies and supported H1, but there B did not flatten after 8 KiB (factor 2.6). Those runs last only 2–6 clock ticks, so that factor is imprecise.
- Each copy includes one `fork()` (built-ins do not `exec()`); the `minishell` start is shared by 10 copies (A: 1).

## 8 Conclusion and future work

The shell meets the specification: every scenario passes, the build has no warnings, and valgrind is clean. The experiments answered RQ1–RQ4 and supported all four hypotheses:
- **E1 (H4):** the order of redirections decides where each stream goes; all six lines matched bash (Section 7.1).
- **E2:** `mydu` time grows linearly with the file count (about 3 µs per file); depth 200 took 4.3 times as long as depth 1 (Section 7.2).
- **E3 (H3):** without tracking `(st_dev, st_ino)`, hard links inflated the total by 10.12 % and 50.21 %; with tracking each inode is counted once (Section 7.2).
- **E4 (H1, H2):** 8 KiB `read()`/`write()` was 1145 times faster than 1-byte calls; the gain per buffer step fell from 5.0 to 1.9 to 1.09 (Section 7.3).

Possible next steps:
- pipes, `&` and job control;
- variable expansion;
- a hash set instead of a linear list for the inode tracking, for very large trees;
- measurements outside WSL and with `fsync()`, to include the disk.

*Repository https://github.com/hamza-nahhas/sysprog-project2; commits per author when this report was built: Hamza Nahhas 63, Obada Smaisem 20, Ahmet Oğan 19.*
