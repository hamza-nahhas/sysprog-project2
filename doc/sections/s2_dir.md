<!-- PART:background -->
### Directory entries, inodes and links

A directory maps names to inode numbers. The inode holds the metadata (type, size, link count) and leads to the data, but not the name. A hard link is a second name for the same inode, so `st_nlink` grows. A symbolic link has its own inode that holds a path. `stat()` follows it to the target, while `lstat()` describes the link itself. Inode numbers are unique only inside one file system, so a file is identified by the pair `(st_dev, st_ino)`. `st_size` is the logical length; the allocated disk blocks can take more or less space.

<!-- PART:design -->
### Module 2: myls and mydu

`myls` copies each name with `strdup()`, because `readdir()` may reuse its buffer. It sorts with `qsort()` and `strcmp()` (C byte order) and hides names that start with `.`. With `-F`, `lstat()` selects `/`, `@` or `*`.

`mydu` walks the tree iteratively:
- **One open `DIR*`.** It reads a directory to the end, pushes the subdirectory paths on a stack, closes the directory, and only then opens the next path. So depth is not limited by descriptors or by the call stack.
- **Two inode sets.** Directories are always stored as `(st_dev, st_ino)`, so no directory is read twice. Regular files are stored only if `st_nlink > 1` (a single name cannot appear twice). `-n` turns off the file set.
- **Symbolic links** are counted but never followed.
- **Errors** name the path and the operation, and the walk continues. An unreadable directory counts in both `dirs` and `errors`.
- **Memory.** Names, paths and sets are growing arrays, freed on every exit path.

<!-- PART:method -->
### E2 and E3: traversal and inode tracking

Both ran on WSL 2 with Ubuntu 26.04 (kernel 6.18), an AMD Ryzen 5 5600H (12 logical cores), 15.3 GiB RAM, ext4 and gcc 15.2. `experiments/gen_tree.sh` builds a chain of nested directories with the files spread evenly over the levels. File *i* has 100 + (37*i* mod 1900) bytes, so the correct totals are known.

- **E2 (RQ2)** varies the number of files (1 000 to 100 000, depth 5) and the depth (1 to 200, 10 000 files). One more tree has three `chmod 000` directories. Each of the 3 runs (after one warm-up) walks the tree 10 times and is divided by 10, because `/usr/bin/time` resolves only 0.01 s.
- **E3 (RQ3, H3)** uses 1 000 files at depth 4, of which 0, 10 or 50 % have a second hard link. `mydu` and `mydu -n` are compared with the generator's totals and with the unique inodes found by `find`.

<!-- PART:results -->
**Table 3.** E2 time per walk in seconds (mean of 3 runs). Files, directories, errors and bytes were correct in every walk.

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

![E2 time vs number of files](../charts/e2_time_vs_files.png){width=49%} ![E2 time vs depth](../charts/e2_time_vs_depth.png){width=49%}

**Figure 2.** E2 time per walk vs number of files. **Figure 3.** E2 time per walk vs depth.

**Table 4.** E3 totals in bytes (1 000 files).

| Files with 2nd link | Expected = `find` | `mydu` | `mydu -n` | Difference | Inflation |
|---:|---:|---:|---:|---:|---:|
| 0 % | 1 036 900 | 1 036 900 | 1 036 900 | 0 | 0.00 % |
| 10 % | 1 036 900 | 1 036 900 | 1 141 800 | 104 900 | 10.12 % |
| 50 % | 1 036 900 | 1 036 900 | 1 557 500 | 520 600 | 50.21 % |

<!-- PART:discussion -->
### File count, depth and double counting

- **Time grows linearly with the number of files** (Figure 2): 10 times more files (10 000 to 100 000) took 10.3 times as long, about 3 µs per file. Each file costs one `lstat()`; system time was 90 % of the total at 100 000 files.
- **Depth costs extra for the same files** (Figure 3). Depth 200 took 4.3 times as long as depth 1. The likely cause is path length: `mydu` passes the whole path to `lstat()`, and the kernel resolves it one component at a time. In the deepest tree a file is about 100 levels deep on average. The 97 % share of system time fits this.
- **H3 is supported.** Without tracking, the total was 10.12 % and 50.21 % too large, exactly the size of the extra names. With tracking it equalled the expected value in all three trees.

Limits:
- The sets use a linear search, O(n) per lookup. E2 has no hard links and few directories, so it does not show this cost.
- The warm-up fills the kernel caches, so disk access is not measured.
- At 1 000 files, one clock step is 0.001 s per walk, so the tree with errors was not measurably faster.
- `mydu` reports logical size, not disk usage.
