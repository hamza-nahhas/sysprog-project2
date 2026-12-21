<!-- PART:background -->
### File descriptors, stdio and links

A file descriptor is the kernel's handle; every `read()`/`write()` on it is a system call. A `FILE*` adds a user-space buffer: `fgetc()`, `fputc()`, `fread()` and `fwrite()` refill or flush it when needed; glibc bypasses it for requests at least as large as the buffer. `link()` adds a second name for an inode (link count +1). `symlink()` makes a new inode holding a path, which `readlink()` returns. `umask()` removes bits only from files created later. `unlink()` removes a name; the inode is freed when its link count is 0 and no descriptor is open.

<!-- PART:design -->
### Module 3: file operations and the copy benchmark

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

<!-- PART:method -->
### E4: copy performance

E4 (RQ4, H1, H2) varies the method (A–D) and the buffer size (128 B, 1 KiB, 8 KiB, 64 KiB for B and D) and records real, user and sys time plus `cmp`. Constant: one 20 MiB random file, one machine (Section 5.0). `experiments/e4_bench.sh` makes one warm-up run, then 3 timed runs. `/usr/bin/time` resolves 0.01 s, so each run copies 10 times and divides by 10 (A: once). The time covers the whole copy, including the writes and the stdio flush in `fclose()`, but no `fsync()`. After the warm-up the source is in the page cache, so disk speed is not measured.

<!-- PART:results -->
**Table 5.** E4 seconds per copy of the 20 MiB file (real per run, means of 3 runs; the final copy of all 30 runs identical by `cmp`).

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

![E4 real time vs buffer size](../charts/e4_real_vs_buffer.png){width=49%} ![E4 user/sys split](../charts/e4_user_sys.png){width=49%}

**Figure 4.** E4 real time per copy vs buffer size (log scales); A and C as reference lines. **Figure 5.** E4 mean user and sys time per copy; A has its own scale.

<!-- PART:discussion -->
### Buffers decide the cost

- **H1 is supported** (Table 5). A took 14.117 s, B with 8 KiB 0.0123 s: about 1145 times faster (B with 128 B: 119 times). A makes about 41.9 million system calls, roughly 0.34 µs each. Sys time is 12.74 s of its 14.12 s (Figure 5).
- **H2 is supported.** In B, 128 B to 1 KiB gave a factor of 5.0, 1 KiB to 8 KiB 1.9, but 8 KiB to 64 KiB only 1.09 (Figure 4). At 8 KiB only 2 560 calls per direction remain. The remaining cost, copying 20 MiB between page cache and user memory, does not depend on the buffer.
- **C is per character but fast.** C was 183 times faster than A. stdio's 4 096-byte buffer (`st_blksize`) leaves only about 5 120 reads and 5 120 writes. The cost moves to user time (Figure 5): 0.060 of 0.077 s, two library calls per byte.
- **D hardly depends on its buffer** (0.016 to 0.012 s). stdio gathers small requests into its 4 KiB buffer (D with 128 B was 7.4 times faster than B with 128 B) and passes 8 and 64 KiB requests straight to the kernel, so D then matches B.

Limits:
- A user time of 0.000 means below the resolution (1 ms per copy).
- Runs varied by 1.8 % for A and 3.9 % (0.003 s) for C; for the fastest configurations the 0.001–0.002 s spread is at the resolution.
- One machine, under WSL 2, whose virtualised kernel may make system calls dearer. S1's cross-check (arm64, btrfs) also gave identical copies and supported H1, but there B did not flatten after 8 KiB (factor 2.6). Those runs last only 2–6 clock ticks, so that factor is imprecise.
- Each copy includes one `fork()` (built-ins do not `exec()`); the `minishell` start is shared by 10 copies (A: 1).
