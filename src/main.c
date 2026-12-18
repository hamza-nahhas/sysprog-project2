/* main.c - entry point of minishell (Student 1). */
#include "shell.h"

#include <stdio.h>
#include <unistd.h>

int main(void)
{
    /* The prompt is printed only for a terminal, so "printf ... | ./minishell"
     * in the tests and experiments produces clean output. */
    return sh_loop(stdin, isatty(STDIN_FILENO));
}
