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
