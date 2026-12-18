/* shell.c - parser, executor and read loop of minishell (Student 1). */
#include "shell.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
        if (*p == '<' || *p == '>') {
            sh_set_err(err, errlen, "unexpected '%c' after '%.*s'", *p, oplen, op);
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

/* Does p start a redirection operator? A digit counts only directly before
 * '<' or '>' and only at the start of a token, so "echo a2>f" keeps "a2". */
static int sh_is_redir_start(const char *p)
{
    return *p == '<' || *p == '>' || (sh_is_digit(*p) && (p[1] == '<' || p[1] == '>'));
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
