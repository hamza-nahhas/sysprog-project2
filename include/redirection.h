#ifndef REDIRECTION_H
#define REDIRECTION_H

typedef enum {
    REDIR_OUT,     /* [N]>  path : open(path, O_WRONLY|O_CREAT|O_TRUNC, 0644), dup2 onto N (default 1) */
    REDIR_APPEND,  /* [N]>> path : open(path, O_WRONLY|O_CREAT|O_APPEND, 0644), dup2 onto N (default 1) */
    REDIR_IN,      /* [N]<  path : open(path, O_RDONLY), dup2 onto N (default 0)                         */
    REDIR_DUP      /* N>&M       : dup2(M, N), e.g. 2>&1                                                  */
} redir_type_t;

typedef struct {
    redir_type_t type;
    int          fd;         /* the descriptor being redirected, 0..9                  */
    int          target_fd;  /* REDIR_DUP only: M in N>&M; -1 otherwise                */
    char        *path;       /* file name (malloc'ed by the parser); NULL for REDIR_DUP */
} redir_t;

/* Apply redirs[0..n-1] strictly LEFT TO RIGHT. Call ONLY in the child, after fork()
 * and before execvp()/the built-in, so the shell's own descriptors never change.
 * Each temporary descriptor from open() is closed right after its dup2(), but only
 * if it differs from the target: "if (tmp != r->fd) close(tmp);" (in "3> f" open()
 * may return 3 itself). On the first failure print
 *   files:   perror("minishell: <path>")
 *   REDIR_DUP: "minishell: <N>>&<M>: <strerror>"   (path is NULL there)
 * and return -1 (the caller then does _exit(1)). Returns 0 on success. */
int redir_apply(const redir_t *redirs, int n);

#endif /* REDIRECTION_H */
