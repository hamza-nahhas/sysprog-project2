/* redirection.c - applies the parsed redirections with open() and dup2() (Student 1). */
#include "redirection.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Same text as perror("minishell: <path>"), written with strerror so the
 * path does not have to be copied into a fixed-size buffer first. */
static void redir_error(const char *path)
{
    fprintf(stderr, "minishell: %s: %s\n", path, strerror(errno));
}

/* Opens r->path and moves the new descriptor onto r->fd. */
static int redir_file(const redir_t *r, int flags)
{
    int tmp;

    /* 0644 is only a request: the process umask still removes bits, exactly as
     * for a file created by bash. The mode is ignored for O_RDONLY. */
    tmp = open(r->path, flags, 0644);
    if (tmp == -1) {
        redir_error(r->path);
        return -1;
    }
    /* open() returns the lowest free descriptor, so in "3> f" it may already be
     * 3; dup2(3, 3) followed by close(3) would then close the redirection. */
    if (tmp != r->fd) {
        if (dup2(tmp, r->fd) == -1) {
            int saved = errno;

            close(tmp);
            errno = saved;
            redir_error(r->path);
            return -1;
        }
        /* The redirection lives on r->fd now; keeping tmp open would leak an
         * extra descriptor into the program started by execvp(). */
        close(tmp);
    }
    return 0;
}

int redir_apply(const redir_t *redirs, int n)
{
    int i;

    /* Strictly left to right: "> f 2>&1" sends both streams to f because fd 1
     * already points at f when 2>&1 copies it, while "2>&1 > f" copies the
     * old fd 1 (the terminal) first. This order is what experiment E1 checks. */
    for (i = 0; i < n; i++) {
        const redir_t *r = &redirs[i];

        switch (r->type) {
        case REDIR_OUT:
            if (redir_file(r, O_WRONLY | O_CREAT | O_TRUNC) == -1)
                return -1;
            break;
        case REDIR_APPEND:
            /* O_APPEND moves the offset to the end before every write(), so
             * the existing contents are kept even if another process writes too. */
            if (redir_file(r, O_WRONLY | O_CREAT | O_APPEND) == -1)
                return -1;
            break;
        case REDIR_IN:
            if (redir_file(r, O_RDONLY) == -1)
                return -1;
            break;
        case REDIR_DUP:
            /* dup2 makes fd share the SAME open file description as target_fd
             * (one offset), unlike opening the file a second time. */
            if (dup2(r->target_fd, r->fd) == -1) {
                fprintf(stderr, "minishell: %d>&%d: %s\n", r->fd, r->target_fd,
                        strerror(errno));
                return -1;
            }
            break;
        default:
            fprintf(stderr, "minishell: unknown redirection type %d\n", (int)r->type);
            return -1;
        }
    }
    return 0;
}
