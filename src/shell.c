/* shell.c - parser, executor and read loop of minishell (Student 1). */
#include "shell.h"

#include "bench.h"
#include "dir_manager.h"
#include "file_ops.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/* Status of the last command, needed by "exit" without an argument. It is a
 * file-scope variable because sh_execute's signature (CONTRACT 4.2) has no
 * parameter for it; sh_loop keeps it up to date. */
static int sh_last_status = 0;

/* Built-ins that run in the forked child, so their output can be redirected
 * like that of an external program (CONTRACT section 6). */
static const struct {
    const char *name;
    builtin_fn fn;
} sh_builtins[] = {
    { "myls", dm_myls },
    { "mydu", dm_mydu },
    { "mylink", fo_mylink },
    { "mysymlink", fo_mysymlink },
    { "myreadlink", fo_myreadlink },
    { "mychmod", fo_mychmod },
    { "myumask", fo_myumask },
    { "myunlink", fo_myunlink },
    { "mycat_bench", bench_mycat },
};

/* ------------------------------------------------------------------ parser */

static int sh_is_blank(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static int sh_is_digit(char c)
{
    return isdigit((unsigned char)c) != 0;
}

static void sh_set_err(char *err, size_t errlen, const char *fmt, ...)
{
    va_list ap;

    if (err == NULL || errlen == 0)
        return;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

/* Reads one word starting at *pp into buf and removes its quotes.
 * A word ends at a blank or at an unquoted '<' or '>', which is why "2>err.txt"
 * and "echo hi>f" work without spaces. Inside '...' every character is literal;
 * inside "..." only \" and \\ are escapes. Returns 0, or -1 on an unclosed quote.
 * buf has room for the whole line, and a word is never longer than the line. */
static int sh_read_word(const char **pp, char *buf)
{
    const char *p = *pp;
    size_t n = 0;

    while (*p != '\0' && !sh_is_blank(*p) && *p != '<' && *p != '>') {
        if (*p == '\'') {
            const char *end = strchr(p + 1, '\'');

            if (end == NULL)
                return -1;
            memcpy(buf + n, p + 1, (size_t)(end - p - 1));
            n += (size_t)(end - p - 1);
            p = end + 1;
        } else if (*p == '"') {
            p++;
            while (*p != '\0' && *p != '"') {
                if (*p == '\\' && (p[1] == '"' || p[1] == '\\'))
                    p++;
                buf[n++] = *p++;
            }
            if (*p == '\0')
                return -1;
            p++;
        } else {
            buf[n++] = *p++;
        }
    }
    buf[n] = '\0';
    *pp = p;
    return 0;
}

/* Does p start a redirection operator? A digit counts only directly before
 * '<' or '>' and only at the start of a token, so "echo a2>f" keeps "a2". */
static int sh_is_redir_start(const char *p)
{
    return *p == '<' || *p == '>' || (sh_is_digit(*p) && (p[1] == '<' || p[1] == '>'));
}

/* A token of 2 or more digits directly followed by '<' or '>' ("10> f"):
 * CONTRACT 4.1 allows only descriptors 0..9. */
static int sh_multi_digit_fd(const char *p)
{
    size_t n = strspn(p, "0123456789");

    return n >= 2 && (p[n] == '<' || p[n] == '>');
}

/* Parses one redirection operator at *pp: [N]> [N]>> [N]< followed by a file
 * name, or [N]>&M. The caller has checked that *pp starts an operator.
 * Returns 0 and fills *r (r->path malloc'ed), or -1 with a message in err. */
static int sh_read_redir(const char **pp, char *buf, redir_t *r, char *err, size_t errlen)
{
    const char *p = *pp;
    const char *op = p;
    int fd = -1;

    if (sh_is_digit(*p))
        fd = *p++ - '0';

    r->target_fd = -1;
    r->path = NULL;
    if (*p == '<') {
        p++;
        if (*p == '<' || *p == '&') {
            sh_set_err(err, errlen, "'%.*s' is not supported", (int)(p - op + 1), op);
            return -1;
        }
        r->type = REDIR_IN;
        r->fd = (fd == -1) ? 0 : fd;
    } else {
        p++;
        r->fd = (fd == -1) ? 1 : fd;
        if (*p == '>') {
            p++;
            r->type = REDIR_APPEND;
        } else if (*p == '&') {
            p++;
            /* Only a single digit 0..9 may follow, and the operator must end
             * there: "2>&1x" or "2>&" are errors, not a file named "1x". */
            if (!sh_is_digit(*p) || (p[1] != '\0' && !sh_is_blank(p[1]) &&
                                     p[1] != '<' && p[1] != '>')) {
                sh_set_err(err, errlen, "expected a descriptor 0-9 after '%.*s'",
                           (int)(p - op), op);
                return -1;
            }
            r->type = REDIR_DUP;
            r->target_fd = *p++ - '0';
            *pp = p;
            return 0;
        } else {
            r->type = REDIR_OUT;
        }
    }

    /* The file name may be attached ("2>err.txt") or separated by blanks. */
    {
        int oplen = (int)(p - op);

        while (sh_is_blank(*p))
            p++;
        if (*p == '\0') {
            sh_set_err(err, errlen, "missing file name after '%.*s'", oplen, op);
            return -1;
        }
        /* "ls > 2>&1" must not create a file named "2": another operator
         * here means the file name is missing, as in bash. "ls > 2" stays a
         * valid file name because no '<' or '>' follows the digit. */
        if (sh_is_redir_start(p) || sh_multi_digit_fd(p)) {
            sh_set_err(err, errlen, "missing file name after '%.*s'", oplen, op);
            return -1;
        }
    }
    if (sh_read_word(&p, buf) == -1) {
        sh_set_err(err, errlen, "unclosed quote");
        return -1;
    }
    r->path = strdup(buf);
    if (r->path == NULL) {
        sh_set_err(err, errlen, "%s", strerror(errno));
        return -1;
    }
    *pp = p;
    return 0;
}

int sh_parse(const char *line, command_t *cmd, char *err, size_t errlen)
{
    const char *p = line;
    char *buf;

    memset(cmd, 0, sizeof(*cmd));
    if (err != NULL && errlen > 0)
        err[0] = '\0';

    /* One scratch buffer as long as the line is big enough for any word. */
    buf = malloc(strlen(line) + 1);
    if (buf == NULL) {
        sh_set_err(err, errlen, "%s", strerror(errno));
        return -1;
    }

    for (;;) {
        while (sh_is_blank(*p))
            p++;
        if (*p == '\0')
            break;

        if (sh_multi_digit_fd(p)) {
            /* bash would read "10>" as descriptor 10; treating "10" as an
             * argument instead would silently do something else. */
            sh_set_err(err, errlen, "descriptor must be 0-9 in '%.*s'",
                       (int)strspn(p, "0123456789") + 1, p);
            goto fail;
        }
        if (sh_is_redir_start(p)) {
            if (cmd->nredirs == SH_MAX_REDIRS) {
                sh_set_err(err, errlen, "too many redirections (max %d)", SH_MAX_REDIRS);
                goto fail;
            }
            if (sh_read_redir(&p, buf, &cmd->redirs[cmd->nredirs], err, errlen) == -1)
                goto fail;
            cmd->nredirs++;
        } else {
            if (cmd->argc == SH_MAX_ARGS) {
                sh_set_err(err, errlen, "too many arguments (max %d)", SH_MAX_ARGS);
                goto fail;
            }
            if (sh_read_word(&p, buf) == -1) {
                sh_set_err(err, errlen, "unclosed quote");
                goto fail;
            }
            cmd->argv[cmd->argc] = strdup(buf);
            if (cmd->argv[cmd->argc] == NULL) {
                sh_set_err(err, errlen, "%s", strerror(errno));
                goto fail;
            }
            cmd->argc++;
        }
    }
    free(buf);

    if (cmd->argc == 0) {
        if (cmd->nredirs > 0) {
            sh_set_err(err, errlen, "missing command before redirection");
            sh_free_command(cmd);
            return -1;
        }
        return 0;
    }
    cmd->argv[cmd->argc] = NULL;
    return 1;

fail:
    free(buf);
    sh_free_command(cmd);
    return -1;
}

void sh_free_command(command_t *cmd)
{
    int i;

    for (i = 0; i < cmd->argc; i++) {
        free(cmd->argv[i]);
        cmd->argv[i] = NULL;
    }
    for (i = 0; i < cmd->nredirs; i++) {
        free(cmd->redirs[i].path);
        cmd->redirs[i].path = NULL;
    }
    cmd->argc = 0;
    cmd->nredirs = 0;
}

/* ---------------------------------------------------------------- executor */

/* "exit" and "cd" must run in the shell process itself: in a child, chdir()
 * would change only the child's directory and exit would end only the child. */
static int sh_builtin_exit(const command_t *cmd, int *should_exit)
{
    long v;
    char *end;

    if (cmd->argc > 2) {
        fprintf(stderr, "minishell: exit: too many arguments\n");
        fprintf(stderr, "usage: exit [status]\n");
        return 2;
    }
    if (cmd->argc == 1) {
        *should_exit = 1;
        return sh_last_status;
    }
    errno = 0;
    v = strtol(cmd->argv[1], &end, 10);
    if (errno != 0 || end == cmd->argv[1] || *end != '\0') {
        fprintf(stderr, "minishell: exit: %s: numeric argument required\n", cmd->argv[1]);
        return 2;
    }
    *should_exit = 1;
    /* The kernel keeps only the low 8 bits of an exit status (0..255). */
    return (int)(((v % 256) + 256) % 256);
}

static int sh_builtin_cd(const command_t *cmd)
{
    const char *dir;

    if (cmd->argc > 2) {
        fprintf(stderr, "minishell: cd: too many arguments\n");
        fprintf(stderr, "usage: cd [dir]\n");
        return 2;
    }
    if (cmd->argc == 1) {
        dir = getenv("HOME");
        if (dir == NULL || dir[0] == '\0') {
            fprintf(stderr, "minishell: cd: HOME not set\n");
            return 1;
        }
    } else {
        dir = cmd->argv[1];
    }
    if (chdir(dir) == -1) {
        fprintf(stderr, "minishell: cd: %s: %s\n", dir, strerror(errno));
        return 1;
    }
    return 0;
}

static builtin_fn sh_find_builtin(const char *name)
{
    size_t i;

    for (i = 0; i < sizeof(sh_builtins) / sizeof(sh_builtins[0]); i++) {
        if (strcmp(sh_builtins[i].name, name) == 0)
            return sh_builtins[i].fn;
    }
    return NULL;
}

/* Runs in the child after fork(); never returns. */
static void sh_child(const command_t *cmd)
{
    builtin_fn fn;

    /* Redirections are applied only here, so the shell's own descriptors
     * 0, 1 and 2 stay untouched for the next command. */
    if (redir_apply(cmd->redirs, cmd->nredirs) == -1)
        _exit(1);

    fn = sh_find_builtin(cmd->argv[0]);
    if (fn != NULL) {
        int status = fn(cmd->argc, (char **)cmd->argv);

        /* _exit() skips stdio cleanup, so the built-in's buffered output has
         * to be written out here or it would be lost. */
        fflush(NULL);
        _exit(status);
    }

    /* execvp searches PATH when argv[0] has no '/', like a real shell. It
     * returns only on failure. */
    execvp(cmd->argv[0], cmd->argv);
    if (errno == ENOENT) {
        fprintf(stderr, "minishell: %s: command not found\n", cmd->argv[0]);
        _exit(127);
    }
    fprintf(stderr, "minishell: %s: %s\n", cmd->argv[0], strerror(errno));
    _exit(126);
}

int sh_execute(const command_t *cmd, int *should_exit)
{
    pid_t pid;
    int st;

    *should_exit = 0;
    if (cmd->argc == 0)
        return 0;
    /* Their redirections are ignored (stated limitation): applying them would
     * change the shell's own descriptors for all later commands. */
    if (strcmp(cmd->argv[0], "exit") == 0)
        return sh_builtin_exit(cmd, should_exit);
    if (strcmp(cmd->argv[0], "cd") == 0)
        return sh_builtin_cd(cmd);

    /* Anything still in the shell's stdio buffers would be copied into the
     * child and printed twice, once by each process. */
    fflush(NULL);
    pid = fork();
    if (pid == -1) {
        perror("minishell: fork");
        return 1;
    }
    if (pid == 0)
        sh_child(cmd);

    /* Waiting for this exact pid keeps the commands sequential and reaps the
     * child, so no zombie is left behind. EINTR only means a signal arrived. */
    while (waitpid(pid, &st, 0) == -1) {
        if (errno != EINTR) {
            perror("minishell: waitpid");
            return 1;
        }
    }
    if (WIFEXITED(st))
        return WEXITSTATUS(st);
    if (WIFSIGNALED(st))
        return 128 + WTERMSIG(st);
    return 1;
}

/* --------------------------------------------------------------- read loop */

int sh_loop(FILE *in, int interactive)
{
    char *line = NULL;
    size_t cap = 0;
    char err[256];

    sh_last_status = 0;
    for (;;) {
        command_t cmd;
        int should_exit = 0;
        int rc;

        if (interactive) {
            fputs(SH_PROMPT, stdout);
            fflush(stdout);
        }
        /* getline() grows the buffer itself, so there is no line length limit. */
        errno = 0;
        if (getline(&line, &cap, in) == -1) {
            if (ferror(in))
                perror("minishell: getline");
            if (interactive)
                putchar('\n');
            break;
        }

        rc = sh_parse(line, &cmd, err, sizeof(err));
        if (rc == 0)
            continue;    /* blank line: the last status is kept */
        if (rc == -1) {
            fprintf(stderr, "minishell: syntax error: %s\n", err);
            sh_last_status = 2;
            continue;
        }
        sh_last_status = sh_execute(&cmd, &should_exit);
        sh_free_command(&cmd);
        if (should_exit)
            break;
    }
    free(line);
    return sh_last_status;
}
