/* file_ops.c - hard/symbolic link, permission and unlink built-ins (Student 3). */
#include "file_ops.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

/* One format for every runtime error: "<cmd>: <path>: <operation>: <reason>". */
static void fo_error(const char *cmd, const char *path, const char *op)
{
    fprintf(stderr, "%s: %s: %s: %s\n", cmd, path, op, strerror(errno));
}

int fo_mylink(int argc, char *argv[])
{
    struct stat st;

    if (argc != 3) {
        fprintf(stderr, "usage: mylink source target\n");
        return 2;
    }
    /* Checked first so that a missing source is reported under its own name;
     * link() alone gives ENOENT for either path. */
    if (lstat(argv[1], &st) == -1) {
        fo_error("mylink", argv[1], "lstat");
        return 1;
    }
    if (link(argv[1], argv[2]) == -1) {
        fo_error("mylink", argv[2], "link");
        return 1;
    }
    /* lstat on the NEW name: a hard link is only a second directory entry for
     * the same inode, so the inode number equals the source's and the link
     * count has gone up by one. */
    if (lstat(argv[2], &st) == -1) {
        fo_error("mylink", argv[2], "lstat");
        return 1;
    }
    printf("mylink: %s -> inode %llu (links=%llu)\n", argv[2],
           (unsigned long long)st.st_ino, (unsigned long long)st.st_nlink);
    return 0;
}

int fo_mysymlink(int argc, char *argv[])
{
    if (argc != 3) {
        fprintf(stderr, "usage: mysymlink target link_name\n");
        return 2;
    }
    /* The target is stored as plain text and is not checked: a symlink to a
     * path that does not exist (dangling link) is legal. */
    if (symlink(argv[1], argv[2]) == -1) {
        fo_error("mysymlink", argv[2], "symlink");
        return 1;
    }
    printf("mysymlink: %s -> %s\n", argv[2], argv[1]);
    return 0;
}

int fo_myreadlink(int argc, char *argv[])
{
    struct stat st;
    size_t size;
    char *buf = NULL;
    char *tmp;
    ssize_t n;

    if (argc != 2) {
        fprintf(stderr, "usage: myreadlink link_name\n");
        return 2;
    }
    /* lstat, not stat: stat would follow the link and describe the target. */
    if (lstat(argv[1], &st) == -1) {
        fo_error("myreadlink", argv[1], "lstat");
        return 1;
    }
    if (!S_ISLNK(st.st_mode)) {
        fprintf(stderr, "myreadlink: %s: not a symbolic link\n", argv[1]);
        return 1;
    }
    /* For a symlink st_size is the length of the target text without a NUL.
     * Some file systems (e.g. /proc) report 0, so start from 256 then. */
    size = st.st_size > 0 ? (size_t)st.st_size + 1 : 256;
    for (;;) {
        tmp = realloc(buf, size);
        if (tmp == NULL) {
            fo_error("myreadlink", argv[1], "realloc");
            free(buf);
            return 1;
        }
        buf = tmp;
        n = readlink(argv[1], buf, size);
        if (n == -1) {
            fo_error("myreadlink", argv[1], "readlink");
            free(buf);
            return 1;
        }
        /* readlink() adds no NUL and truncates silently. A full buffer means
         * the link may have been replaced by a longer one since lstat(),
         * so try again with a bigger buffer. */
        if ((size_t)n < size)
            break;
        if (size > SIZE_MAX / 2) {
            errno = ENAMETOOLONG;
            fo_error("myreadlink", argv[1], "readlink");
            free(buf);
            return 1;
        }
        size *= 2;
    }
    buf[n] = '\0';
    printf("%s\n", buf);
    free(buf);
    return 0;
}

/* Parses an octal number in [0, max] into *out. Returns 0 on success, -1 for an
 * empty string, a sign or leading space, trailing characters, or a value out of
 * range. strtol() alone would accept " 12", "-5" and "64x", so the first
 * character and the end pointer are checked as well. */
static int parse_octal(const char *s, long max, mode_t *out)
{
    char *end;
    long v;

    if (s[0] < '0' || s[0] > '7')
        return -1;
    errno = 0;
    v = strtol(s, &end, 8);
    if (errno != 0 || *end != '\0' || v < 0 || v > max)
        return -1;
    *out = (mode_t)v;
    return 0;
}

int fo_mychmod(int argc, char *argv[])
{
    struct stat st;
    mode_t mode;

    if (argc != 3) {
        fprintf(stderr, "usage: mychmod mode file   (mode in octal, 0..7777)\n");
        return 2;
    }
    if (parse_octal(argv[1], 07777, &mode) == -1) {
        fprintf(stderr, "mychmod: %s: invalid mode\n", argv[1]);
        fprintf(stderr, "usage: mychmod mode file   (mode in octal, 0..7777)\n");
        return 2;
    }
    if (stat(argv[2], &st) == -1) {
        fo_error("mychmod", argv[2], "stat");
        return 1;
    }
    if (chmod(argv[2], mode) == -1) {
        fo_error("mychmod", argv[2], "chmod");
        return 1;
    }
    /* & 07777 drops the file type bits and keeps setuid/setgid/sticky + rwx. */
    printf("mychmod: %s %04o -> %04o\n", argv[2],
           (unsigned)(st.st_mode & 07777), (unsigned)mode);
    return 0;
}

int fo_myumask(int argc, char *argv[])
{
    const char *path = "umask_demo.txt";
    mode_t mask, old;
    struct stat st;
    int fd, err;

    if (argc != 2 && argc != 3) {
        fprintf(stderr, "usage: myumask mask [file]   (mask in octal, 0..777)\n");
        return 2;
    }
    if (parse_octal(argv[1], 0777, &mask) == -1) {
        fprintf(stderr, "myumask: %s: invalid mask\n", argv[1]);
        fprintf(stderr, "usage: myumask mask [file]   (mask in octal, 0..777)\n");
        return 2;
    }
    if (argc == 3)
        path = argv[2];

    old = umask(mask);
    /* O_EXCL: the mask is applied only when open() creates the file. Reusing
     * an existing file would show its old mode, not the effect of the mask. */
    fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
    err = errno;
    /* Built-ins run in a forked child, so the new mask would vanish anyway;
     * restoring it keeps the demo limited to this one creation. */
    umask(old);
    if (fd == -1) {
        errno = err;
        if (errno == EEXIST)
            fprintf(stderr, "myumask: %s: file exists (the mask only applies "
                            "when a file is created; remove it first)\n", path);
        else
            fo_error("myumask", path, "open");
        return 1;
    }
    if (fstat(fd, &st) == -1) {
        fo_error("myumask", path, "fstat");
        close(fd);
        return 1;
    }
    if (close(fd) == -1) {
        fo_error("myumask", path, "close");
        return 1;
    }
    /* actual = requested & ~mask, read back from the inode, not computed. */
    printf("myumask: old=%04o new=%04o requested=0666 actual=%04o file=%s\n",
           (unsigned)old, (unsigned)mask, (unsigned)(st.st_mode & 07777), path);
    return 0;
}

/* myunlink -k: shows that unlink() removes only the NAME. The open descriptor
 * still references the inode, so the data stays readable until close(). */
static int unlink_demo(const char *path)
{
    struct stat st;
    char buf[4096];
    ssize_t n;
    long long total = 0;
    int fd, exists;

    /* Only a regular file shows the effect: open() would follow a symlink to
     * another inode while unlink() removes the link itself, and a directory
     * cannot be unlinked at all. O_NOFOLLOW makes open() fail (ELOOP) if the
     * name became a symlink after the lstat() check, and O_NONBLOCK keeps it
     * from waiting for a writer if the name became a FIFO (no effect on a
     * regular file). */
    if (lstat(path, &st) == -1) {
        fo_error("myunlink", path, "lstat");
        return 1;
    }
    if (!S_ISREG(st.st_mode)) {
        fprintf(stderr, "myunlink: %s: -k needs a regular file\n", path);
        return 1;
    }
    fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd == -1) {
        fo_error("myunlink", path, "open");
        return 1;
    }
    if (fstat(fd, &st) == -1) {
        fo_error("myunlink", path, "fstat");
        close(fd);
        return 1;
    }
    if (!S_ISREG(st.st_mode)) {    /* replaced by a directory in between */
        fprintf(stderr, "myunlink: %s: -k needs a regular file\n", path);
        close(fd);
        return 1;
    }
    printf("UNLINK_DEMO open fd=%d file=%s nlink=%llu\n", fd, path,
           (unsigned long long)st.st_nlink);

    if (unlink(path) == -1) {
        fo_error("myunlink", path, "unlink");
        close(fd);
        return 1;
    }
    if (stat(path, &st) == 0) {
        exists = 1;
    } else if (errno == ENOENT) {
        exists = 0;
    } else {
        fo_error("myunlink", path, "stat");
        close(fd);
        return 1;
    }
    printf("UNLINK_DEMO unlink done name_exists=%s\n", exists ? "yes" : "no");

    /* fstat works on the descriptor, so it still reaches the nameless inode. */
    if (fstat(fd, &st) == -1) {
        fo_error("myunlink", path, "fstat");
        close(fd);
        return 1;
    }
    printf("UNLINK_DEMO fstat nlink=%llu size=%llu\n",
           (unsigned long long)st.st_nlink, (unsigned long long)st.st_size);

    for (;;) {
        n = read(fd, buf, sizeof buf);
        if (n > 0)
            total += n;
        else if (n == 0 || errno != EINTR)
            break;
    }
    if (n == -1) {
        fo_error("myunlink", path, "read");
        close(fd);
        return 1;
    }
    printf("UNLINK_DEMO read_after_unlink=%lld bytes\n", total);

    if (close(fd) == -1) {
        fo_error("myunlink", path, "close");
        return 1;
    }
    printf("UNLINK_DEMO close done (last reference gone, kernel frees the inode)\n");
    return 0;
}

int fo_myunlink(int argc, char *argv[])
{
    if (argc == 3 && strcmp(argv[1], "-k") == 0)
        return unlink_demo(argv[2]);
    if (argc != 2 || strcmp(argv[1], "-k") == 0) {
        fprintf(stderr, "usage: myunlink [-k] file\n");
        return 2;
    }
    if (unlink(argv[1]) == -1) {
        fo_error("myunlink", argv[1], "unlink");
        return 1;
    }
    printf("myunlink: removed %s\n", argv[1]);
    return 0;
}
