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
 * Returns 0, or -1 with nothing left open. */
static int open_pair(const char *src, const char *dst, int *in, int *out)
{
    if (remove_target(dst) == -1)
        return -1;
    *in = open(src, O_RDONLY);
    if (*in == -1) {
        bench_error(src, "open");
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
    while ((n = read(in, &c, 1)) == 1) {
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
    while ((n = read(in, buf, bufsize)) > 0) {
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

    if (remove_target(dst) == -1)
        return -1;
    *in = fopen(src, "rb");
    if (*in == NULL) {
        bench_error(src, "fopen");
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
 * ferror, fflush and fclose of the target are all checked. */
static int close_streams(FILE *in, FILE *out, const char *src, const char *dst)
{
    int rc = 0;

    if (ferror(out) || fflush(out) == EOF) {
        bench_error(dst, "write");
        rc = -1;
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
    if (close_streams(in, out, src, dst) == -1)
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
    if (close_streams(in, out, src, dst) == -1)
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
        n = read(fd, buf + got, len - got);
        if (n == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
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
