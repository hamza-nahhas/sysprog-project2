/* file_ops.c - hard/symbolic link, permission and unlink built-ins (Student 3). */
#include "file_ops.h"

#include <errno.h>
#include <fcntl.h>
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
            fo_error("myreadlink", argv[1], "malloc");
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
        size *= 2;
    }
    buf[n] = '\0';
    printf("%s\n", buf);
    free(buf);
    return 0;
}
