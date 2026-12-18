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
