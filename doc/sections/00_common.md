<!-- PART:intro -->
The aim of the project is a small Linux command interpreter in C that combines the main topics of the course:
- process creation and waiting;
- file descriptors and redirection;
- directory traversal with file metadata;
- links and permissions;
- the cost of system calls compared with buffered library I/O.

`minishell` runs external programs and eleven built-in commands (nine file tools plus `cd` and `exit`), and applies `>`, `>>`, `<`, `2>`, `2>&1` and `N>` from left to right. Four experiments (E1–E4) answer the research questions RQ1–RQ4 and test the hypotheses H1–H4 with experimental results.

<!-- PART:architecture -->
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

**Table 1.** Task allocation.

| Student | Module and files | Research question / experiment |
|---|---|---|
| Obada Smaisem (S1) | mini-shell and redirection: `shell.c`, `redirection.c`, `main.c` | RQ1, H4 / E1 |
| Ahmet Oğan (S2) | directory and inode analysis: `dir_manager.c` | RQ2, RQ3, H3 / E2, E3 |
| Hamza Nahhas (S3) | file operations and benchmark: `file_ops.c`, `bench.c`; Makefile, test framework | RQ4, H1, H2 / E4 |

Integration, the README, the shared test data, the cross-checks of results and this report were joint work. Each pull request was reviewed by another member before it was merged.

<!-- PART:questions -->
The experiments answer the four research questions of the specification and test its four hypotheses. Each hypothesis is judged supported, partially supported or rejected in Section 7.
- **RQ1 (E1):** how does the order of redirections affect the targets of stdout and stderr? **H4:** `cmd > f 2>&1` and `cmd 2>&1 > f` send the output to different targets, because redirections are applied from left to right.
- **RQ2 (E2):** how does traversal change as the number of files and the depth grow?
- **RQ3 (E3):** how far is the total size off when hard links are not tracked? **H3:** without tracking, a file with several names is counted more than once.
- **RQ4 (E4):** how do copies with system calls and with the C library differ in speed? **H1:** 1-byte `read()`/`write()` is slower than buffered `read()`/`write()`. **H2:** a larger buffer helps at first, but not at the same rate for every size.

<!-- PART:environment -->
Every result file in `experiments/results/` starts with the output of `experiments/env.sh`: date, kernel, distribution, CPU, cores, RAM, file system and gcc version. Within one experiment, all runs used the same machine and the same file system.

- **E1:** an Ubuntu 24.04.5 VM (kernel 7.2, arm64, 7 cores, 3.9 GiB RAM, btrfs, gcc 13.3). It needs no timing.
- **E2/E3:** the environment is given in Section 5.2.
- **E4:** WSL 2 with Ubuntu 24.04.3 (kernel 5.15) on an Intel Core Ultra 5 125H, 18 logical cores, 7.5 GiB RAM, ext4, gcc 13.3.
- **Timing:** all timed runs use `/usr/bin/time -f "%e %U %S"` around one `minishell` run, after one discarded warm-up run, with 3 repetitions.
- **Location:** on WSL, the experiments ran on the Linux file system, not on `/mnt/c`.

<!-- PART:tests -->
`make test` runs `tests/test_suite.sh`. It creates a temporary directory with `mktemp -d`, sources the three case files, and compares the shell's stdout, stderr, exit status and the files it leaves with expected values. It prints a PASS/FAIL/SKIP table and exits non-zero on any failure. `make valgrind` runs a built-in script twice under valgrind: once for memory errors and leaks, and once for descriptors left open. It was clean on valgrind 3.22 and 3.26.

**Table 6.** Test results on the merged `main` (`doc/test_results.txt`).

| Owner | Test IDs | Checks | PASS | FAIL |
|---|---|---:|---:|---:|
| S1 shell | T01–T03, T04a/b, T05, T11, T12 | 43 | 43 | 0 |
| S2 directories | T06, T07, T13, T14 | 18 | 18 | 0 |
| S3 file operations | T08–T10, T15 | 28 | 28 | 0 |
| **Total** | 16 test IDs | **89** | **89** | **0** |

<!-- PART:conclusion -->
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
