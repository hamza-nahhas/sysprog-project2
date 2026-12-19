# E1: redirection order (minishell vs bash)

```
date: 2026-12-19 17:25:39 +0300
kernel: Linux 7.2.12-orbstack-00394-gbecdd6130068
distribution: Ubuntu 24.04.5 LTS
cpu: -
cores: 7
ram: 3.9 GiB
filesystem: btrfs (/home/obadafadi/e1run.E2cl/experiments/work/e1)
gcc: gcc (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0
```

Command on every line: `sh -c 'echo OUTPUT-LINE; echo ERR >&2'` followed by the redirections below.
Each line ran once in minishell and once in bash (`LC_ALL=C`, fresh directory each).
"Same as bash" = identical files, identical terminal stdout/stderr and identical exit status.

| # | Redirections | stdout went to | stderr went to | Files after the run | Same as bash |
|---|---|---|---|---|---|
| 1 | `>f 2>&1` | f | f | f="OUTPUT-LINE\nERR\n" | yes |
| 2 | `2>&1 >f` | f | terminal-stdout | f="OUTPUT-LINE\n" | yes |
| 3 | `2>e >o` | o | e | e="ERR\n" o="OUTPUT-LINE\n" | yes |
| 4 | `>>f 2>&1` (f = "seed") | f | f | f="seed\nOUTPUT-LINE\nERR\n" | yes |
| 5 | `2>&1` | terminal-stdout | terminal-stdout | (none) | yes |
| 6 | `>f 2>f` | overwritten in f | f | f="ERR\nUT-LINE\n" | yes |

Result: all 6 lines give exactly the same result in minishell and bash.
