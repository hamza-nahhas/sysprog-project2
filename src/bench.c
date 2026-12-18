/* bench.c - four ways to copy a file, measured in experiment E4 (Student 3).
 *   A: read()/write() one byte per system call
 *   B: read()/write() with a user buffer of bufsize bytes
 *   C: fgetc()/fputc() (stdio buffers the bytes inside the library)
 *   D: fread()/fwrite() with a user buffer of bufsize bytes */
#include "bench.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

static void bench_error(const char *path, const char *op)
{
    fprintf(stderr, "mycat_bench: %s: %s: %s\n", path, op, strerror(errno));
}

/* Every run starts from a newly created target, so no run pays for
 * truncating the blocks of an earlier copy. */
static int remove_target(const char *dst)
{
    if (unlink(dst) == -1 && errno != ENOENT) {
        bench_error(dst, "unlink");
        return -1;
    }
    return 0;
}

/* Opens src for reading and a new dst for writing.
 * Returns 0, or -1 with nothing left open. The source is opened first, so an
 * unreadable source never costs the old target. */
static int open_pair(const char *src, const char *dst, int *in, int *out)
{
    *in = open(src, O_RDONLY);
    if (*in == -1) {
        bench_error(src, "open");
        return -1;
    }
    if (remove_target(dst) == -1) {
        close(*in);
        return -1;
    }
    *out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (*out == -1) {
        bench_error(dst, "open");
        close(*in);
        return -1;
    }
    return 0;
}

/* A failed close() of the target can mean that written data was lost,
 * so it makes the copy fail. */
static int close_pair(int in, int out, const char *src, const char *dst)
{
    int rc = 0;

    if (close(out) == -1) {
        bench_error(dst, "close");
        rc = -1;
    }
    if (close(in) == -1) {
        bench_error(src, "close");
        rc = -1;
    }
    return rc;
}

/* read() that is started again when a signal interrupts it before any data
 * arrives; any other result goes back to the caller unchanged. */
static ssize_t read_retry(int fd, void *buf, size_t len)
{
    ssize_t n;

    do
        n = read(fd, buf, len);
    while (n == -1 && errno == EINTR);
    return n;
}

/* write() may write fewer bytes than asked (signal, full disk or pipe),
 * so the rest is written in further calls. Returns 0, or -1 with errno set. */
static int write_all(int fd, const char *buf, size_t len)
{
    ssize_t w;

    while (len > 0) {
        w = write(fd, buf, len);
        if (w == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (w == 0) {    /* no progress: stop instead of looping forever */
            errno = EIO;
            return -1;
        }
        buf += w;
        len -= (size_t)w;
    }
    return 0;
}

long long bench_copy_sys_byte(const char *src, const char *dst)
{
    int in, out, ok = 1;
    char c;
    ssize_t n;
    long long total = 0;

    if (open_pair(src, dst, &in, &out) == -1)
        return -1;
    /* Two system calls per byte: this per-call cost is what method A measures. */
    while ((n = read_retry(in, &c, 1)) == 1) {
        if (write_all(out, &c, 1) == -1) {
            bench_error(dst, "write");
            ok = 0;
            break;
        }
        total++;
    }
    if (ok && n == -1) {
        bench_error(src, "read");
        ok = 0;
    }
    if (close_pair(in, out, src, dst) == -1)
        ok = 0;
    return ok ? total : -1;
}

long long bench_copy_sys_buf(const char *src, const char *dst, size_t bufsize)
{
    int in, out, ok = 1;
    char *buf;
    ssize_t n;
    long long total = 0;

    if (bufsize == 0) {
        fprintf(stderr, "mycat_bench: buffer size must be at least 1\n");
        return -1;
    }
    buf = malloc(bufsize);
    if (buf == NULL) {
        bench_error(dst, "malloc");
        return -1;
    }
    if (open_pair(src, dst, &in, &out) == -1) {
        free(buf);
        return -1;
    }
    /* read() returns 0 only at end of file; a short read is normal and the
     * n bytes it returned are simply copied. */
    while ((n = read_retry(in, buf, bufsize)) > 0) {
        if (write_all(out, buf, (size_t)n) == -1) {
            bench_error(dst, "write");
            ok = 0;
            break;
        }
        total += n;
    }
    if (ok && n == -1) {
        bench_error(src, "read");
        ok = 0;
    }
    free(buf);
    if (close_pair(in, out, src, dst) == -1)
        ok = 0;
    return ok ? total : -1;
}

/* Same as open_pair, with stdio streams. The target is created with open()
 * so its mode is 0644 like in methods A and B, then wrapped by fdopen(). */
static int open_streams(const char *src, const char *dst, FILE **in, FILE **out)
{
    int fd;

    *in = fopen(src, "rb");
    if (*in == NULL) {
        bench_error(src, "fopen");
        return -1;
    }
    if (remove_target(dst) == -1) {
        fclose(*in);
        return -1;
    }
    fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd == -1) {
        bench_error(dst, "open");
        fclose(*in);
        return -1;
    }
    *out = fdopen(fd, "wb");
    if (*out == NULL) {
        bench_error(dst, "fdopen");
        close(fd);
        fclose(*in);
        return -1;
    }
    return 0;
}

/* The last block of a stdio copy is still in the library buffer: fflush()
 * (or fclose()) does the final write(). If it fails, data is lost, so
 * fflush, ferror and fclose of the target are all checked. failed = the copy
 * loop already reported an error, so it is not reported a second time. */
static int close_streams(FILE *in, FILE *out, const char *src, const char *dst,
                         int failed)
{
    int rc = failed ? -1 : 0;

    if (!failed) {
        if (fflush(out) == EOF) {
            bench_error(dst, "write");
            rc = -1;
        } else if (ferror(out)) {
            /* ferror() does not set errno, so no strerror() here */
            fprintf(stderr, "mycat_bench: %s: write error\n", dst);
            rc = -1;
        }
    }
    if (fclose(out) == EOF && rc == 0) {
        bench_error(dst, "fclose");
        rc = -1;
    }
    if (fclose(in) == EOF) {
        bench_error(src, "fclose");
        rc = -1;
    }
    return rc;
}

long long bench_copy_stdio_char(const char *src, const char *dst)
{
    FILE *in, *out;
    int c;    /* int, not char: EOF (-1) must stay different from the byte 0xFF */
    int ok = 1;
    long long total = 0;

    if (open_streams(src, dst, &in, &out) == -1)
        return -1;
    while ((c = fgetc(in)) != EOF) {
        if (fputc(c, out) == EOF) {
            bench_error(dst, "fputc");
            ok = 0;
            break;
        }
        total++;
    }
    /* fgetc() returns EOF for both end of file and an error. */
    if (ok && ferror(in)) {
        bench_error(src, "fgetc");
        ok = 0;
    }
    if (close_streams(in, out, src, dst, !ok) == -1)
        ok = 0;
    return ok ? total : -1;
}

long long bench_copy_stdio_buf(const char *src, const char *dst, size_t bufsize)
{
    FILE *in, *out;
    char *buf;
    size_t n;
    int ok = 1;
    long long total = 0;

    if (bufsize == 0) {
        fprintf(stderr, "mycat_bench: buffer size must be at least 1\n");
        return -1;
    }
    buf = malloc(bufsize);
    if (buf == NULL) {
        bench_error(dst, "malloc");
        return -1;
    }
    if (open_streams(src, dst, &in, &out) == -1) {
        free(buf);
        return -1;
    }
    while ((n = fread(buf, 1, bufsize, in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            bench_error(dst, "fwrite");
            ok = 0;
            break;
        }
        total += (long long)n;
    }
    if (ok && ferror(in)) {
        bench_error(src, "fread");
        ok = 0;
    }
    free(buf);
    if (close_streams(in, out, src, dst, !ok) == -1)
        ok = 0;
    return ok ? total : -1;
}

#define VERIFY_CHUNK 65536

/* Reads up to len bytes, continuing after short reads.
 * Returns the number of bytes read (less than len only at end of file) or -1. */
static ssize_t read_full(int fd, char *buf, size_t len)
{
    size_t got = 0;
    ssize_t n;

    while (got < len) {
        n = read_retry(fd, buf + got, len - got);
        if (n == -1)
            return -1;
        if (n == 0)
            break;
        got += (size_t)n;
    }
    return (ssize_t)got;
}

int bench_verify(const char *src, const char *dst)
{
    static char b1[VERIFY_CHUNK], b2[VERIFY_CHUNK];
    struct stat s1, s2;
    int f1, f2, result = -1;
    ssize_t n1, n2;

    if (stat(src, &s1) == -1) {
        bench_error(src, "stat");
        return -1;
    }
    if (stat(dst, &s2) == -1) {
        bench_error(dst, "stat");
        return -1;
    }
    /* Different sizes: no need to read a single byte. */
    if (s1.st_size != s2.st_size)
        return 0;

    f1 = open(src, O_RDONLY);
    if (f1 == -1) {
        bench_error(src, "open");
        return -1;
    }
    f2 = open(dst, O_RDONLY);
    if (f2 == -1) {
        bench_error(dst, "open");
        close(f1);
        return -1;
    }
    for (;;) {
        n1 = read_full(f1, b1, sizeof b1);
        if (n1 == -1) {
            bench_error(src, "read");
            break;
        }
        n2 = read_full(f2, b2, sizeof b2);
        if (n2 == -1) {
            bench_error(dst, "read");
            break;
        }
        if (n1 != n2 || memcmp(b1, b2, (size_t)n1) != 0) {
            result = 0;
            break;
        }
        if (n1 == 0) {
            result = 1;
            break;
        }
    }
    if (close(f1) == -1) {
        bench_error(src, "close");
        result = -1;
    }
    if (close(f2) == -1) {
        bench_error(dst, "close");
        result = -1;
    }
    return result;
}

#define BENCH_USAGE "usage: mycat_bench [-m A|B|C|D] [-b bytes] source target\n"
#define BENCH_MAX_BUF (64UL * 1024 * 1024)

/* The full run, in the order of CONTRACT 5.5. */
static const struct {
    char        method;
    size_t      bufsize;
    const char *suffix;
} configs[] = {
    {'A', 1, ".A"},       {'B', 128, ".B128"},   {'B', 1024, ".B1024"},
    {'B', 8192, ".B8192"}, {'B', 65536, ".B65536"}, {'C', 1, ".C"},
    {'D', 128, ".D128"},   {'D', 1024, ".D1024"},  {'D', 8192, ".D8192"},
    {'D', 65536, ".D65536"},
};
#define NCONFIGS (sizeof configs / sizeof configs[0])
#define MAX_SUFFIX 8    /* strlen(".D65536") + 1 */

static long long run_method(char method, const char *src, const char *dst,
                            size_t bufsize)
{
    switch (method) {
    case 'A': return bench_copy_sys_byte(src, dst);
    case 'B': return bench_copy_sys_buf(src, dst, bufsize);
    case 'C': return bench_copy_stdio_char(src, dst);
    case 'D': return bench_copy_stdio_buf(src, dst, bufsize);
    }
    return -1;
}

/* Decimal buffer size in [1, BENCH_MAX_BUF]; no sign, no trailing characters. */
static int parse_size(const char *s, size_t *out)
{
    char *end;
    unsigned long v;

    if (s[0] < '0' || s[0] > '9')
        return -1;
    errno = 0;
    v = strtoul(s, &end, 10);
    if (errno != 0 || *end != '\0' || v == 0 || v > BENCH_MAX_BUF)
        return -1;
    *out = (size_t)v;
    return 0;
}

/* 1 if dst exists and is the same file as src (same device and inode, so a
 * hard link or "./x" vs "x" is caught too), 0 if not, -1 on error.
 * Checked before anything is unlinked: copying a file onto itself would
 * first delete the source. */
static int same_file(const struct stat *src_st, const char *dst)
{
    struct stat st;

    if (stat(dst, &st) == -1) {
        if (errno == ENOENT)
            return 0;
        bench_error(dst, "stat");
        return -1;
    }
    return st.st_dev == src_st->st_dev && st.st_ino == src_st->st_ino;
}

static void print_line(char method, size_t bufsize, long long bytes,
                       const char *target, const char *verify)
{
    if (method == 'A' || method == 'C')
        bufsize = 1;    /* both move one byte per library or system call */
    printf("BENCH method=%c buf=%lu bytes=%lld target=%s verify=%s\n",
           method, (unsigned long)bufsize, bytes, target, verify);
}

static int run_full(const char *src, const struct stat *src_st, const char *dst)
{
    char *target;
    size_t i;
    long long bytes;
    int v, rc = 0;

    target = malloc(strlen(dst) + MAX_SUFFIX);
    if (target == NULL) {
        bench_error(dst, "malloc");
        return 1;
    }
    for (i = 0; i < NCONFIGS; i++) {
        sprintf(target, "%s%s", dst, configs[i].suffix);
        v = same_file(src_st, target);
        if (v != 0) {
            if (v == 1)
                fprintf(stderr, "mycat_bench: %s: same file as the source, refused\n",
                        target);
            free(target);
            return 1;
        }
    }
    for (i = 0; i < NCONFIGS; i++) {
        sprintf(target, "%s%s", dst, configs[i].suffix);
        bytes = run_method(configs[i].method, src, target, configs[i].bufsize);
        /* A failed copy still gets its line (bytes=-1), so the output always
         * has one line per configuration in the same order. */
        v = bytes == -1 ? 0 : bench_verify(src, target);
        if (v != 1)
            rc = 1;
        print_line(configs[i].method, configs[i].bufsize, bytes, target,
                   v == 1 ? "OK" : "FAIL");
    }
    free(target);
    return rc;
}

int bench_mycat(int argc, char *argv[])
{
    struct stat src_st;
    char method = 0;
    size_t bufsize = 0;
    int have_b = 0, i = 1, v;
    long long bytes;

    while (i < argc && argv[i][0] == '-') {
        if (strcmp(argv[i], "-m") == 0 && i + 1 < argc) {
            if (strlen(argv[i + 1]) != 1 || strchr("ABCD", argv[i + 1][0]) == NULL) {
                fprintf(stderr, "mycat_bench: %s: invalid method\n" BENCH_USAGE,
                        argv[i + 1]);
                return 2;
            }
            method = argv[i + 1][0];
        } else if (strcmp(argv[i], "-b") == 0 && i + 1 < argc) {
            if (parse_size(argv[i + 1], &bufsize) == -1) {
                fprintf(stderr, "mycat_bench: %s: invalid buffer size (1..%lu)\n"
                        BENCH_USAGE, argv[i + 1], BENCH_MAX_BUF);
                return 2;
            }
            have_b = 1;
        } else {
            fprintf(stderr, BENCH_USAGE);
            return 2;
        }
        i += 2;
    }
    if (argc - i != 2) {
        fprintf(stderr, BENCH_USAGE);
        return 2;
    }
    if (method == 0 && have_b) {
        fprintf(stderr, "mycat_bench: -b needs -m B or -m D\n" BENCH_USAGE);
        return 2;
    }
    if ((method == 'B' || method == 'D') && !have_b) {
        fprintf(stderr, "mycat_bench: -m %c needs -b bytes\n" BENCH_USAGE, method);
        return 2;
    }

    if (stat(argv[i], &src_st) == -1) {
        bench_error(argv[i], "stat");
        return 1;
    }
    if (!S_ISREG(src_st.st_mode)) {
        fprintf(stderr, "mycat_bench: %s: not a regular file\n", argv[i]);
        return 1;
    }
    if (method == 0)
        return run_full(argv[i], &src_st, argv[i + 1]);

    /* One configuration, no verification: an external /usr/bin/time then
     * measures only the copy (the experiment script runs cmp afterwards). */
    v = same_file(&src_st, argv[i + 1]);
    if (v != 0) {
        if (v == 1)
            fprintf(stderr, "mycat_bench: %s: same file as the source, refused\n",
                    argv[i + 1]);
        return 1;
    }
    bytes = run_method(method, argv[i], argv[i + 1], bufsize);
    if (bytes == -1)
        return 1;
    print_line(method, bufsize, bytes, argv[i + 1], "SKIP");
    return 0;
}
