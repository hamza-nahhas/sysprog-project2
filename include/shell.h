#ifndef SHELL_H
#define SHELL_H

#include <stddef.h>
#include <stdio.h>
#include "redirection.h"

#define SH_MAX_ARGS    64
#define SH_MAX_REDIRS  16
#define SH_PROMPT      "minishell$ "

typedef struct {
    int     argc;
    char   *argv[SH_MAX_ARGS + 1];    /* NULL-terminated; each string malloc'ed       */
    int     nredirs;
    redir_t redirs[SH_MAX_REDIRS];    /* in the order written = order of application */
} command_t;

/* Same signature for every built-in. Returns the exit status (0, 1 or 2). */
typedef int (*builtin_fn)(int argc, char *argv[]);

/* Parse one input line.
 * Returns  1: command parsed (caller must call sh_free_command),
 *          0: empty or blank line (nothing allocated),
 *         -1: syntax error, a message is written into err (nothing left allocated).
 * Splits on blanks (space, tab, '\r', '\n'); '...' and "..." form one argument
 * (quotes removed, no escapes inside '...'); redirection operators are recognised
 * ONLY outside quotes, attached ("2>err.txt") or separate. A line with
 * redirections but no command ("> f") is a syntax error. */
int  sh_parse(const char *line, command_t *cmd, char *err, size_t errlen);
void sh_free_command(command_t *cmd);

/* Run one parsed command; see section 6. Returns its exit status
 * (128 + signal number if it was killed by a signal). Sets *should_exit for "exit". */
int  sh_execute(const command_t *cmd, int *should_exit);

/* Main loop: read lines with getline() from in until EOF or "exit".
 * Prints SH_PROMPT only if interactive. Returns the last exit status. */
int  sh_loop(FILE *in, int interactive);

#endif /* SHELL_H */
