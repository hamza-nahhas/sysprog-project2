#include "dir_manager.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Growing array of names copied out of readdir(). The copy is needed because
 * readdir() may reuse its struct dirent buffer on the next call. */
typedef struct {
    char  **items;
    size_t  count;
    size_t  cap;
} name_list_t;

static void names_free(name_list_t *nl)
{
    for (size_t i = 0; i < nl->count; i++)
        free(nl->items[i]);
    free(nl->items);
    nl->items = NULL;
    nl->count = nl->cap = 0;
}

/* Takes ownership of name on success; on failure the caller still owns it. */
static int names_push(name_list_t *nl, char *name)
{
    if (nl->count == nl->cap) {
        size_t ncap = nl->cap ? nl->cap * 2 : 16;
        char **tmp = realloc(nl->items, ncap * sizeof *tmp);
        if (tmp == NULL)
            return -1;
        nl->items = tmp;
        nl->cap = ncap;
    }
    nl->items[nl->count++] = name;
    return 0;
}

/* Reads every visible name of path into nl. Returns 0, or -1 after printing
 * the error (nl then holds whatever was read and must still be freed). */
static int read_visible_names(const char *path, name_list_t *nl)
{
    DIR *d = opendir(path);
    if (d == NULL) {
        fprintf(stderr, "myls: %s: %s\n", path, strerror(errno));
        return -1;
    }

    int rc = 0;
    for (;;) {
        /* readdir() returns NULL both at the end and on error; only errno
         * tells them apart, so it must be cleared before every call. */
        errno = 0;
        struct dirent *de = readdir(d);
        if (de == NULL) {
            if (errno != 0) {
                fprintf(stderr, "myls: %s: %s\n", path, strerror(errno));
                rc = -1;
            }
            break;
        }
        if (de->d_name[0] == '.')
            continue;               /* hidden names, as ls does by default */

        char *copy = strdup(de->d_name);
        if (copy == NULL || names_push(nl, copy) != 0) {
            fprintf(stderr, "myls: %s: %s\n", path, strerror(errno));
            free(copy);
            rc = -1;
            break;
        }
    }

    if (closedir(d) != 0) {
        fprintf(stderr, "myls: %s: %s\n", path, strerror(errno));
        rc = -1;
    }
    return rc;
}

int dm_myls(int argc, char *argv[])
{
    int classify = 0;
    const char *dir = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-F") == 0) {
            classify = 1;
        } else if (argv[i][0] == '-' || dir != NULL) {
            fprintf(stderr, "usage: myls [-F] [directory]\n");
            return 2;
        } else {
            dir = argv[i];
        }
    }
    if (dir == NULL)
        dir = ".";
    (void)classify;

    name_list_t nl = { NULL, 0, 0 };
    if (read_visible_names(dir, &nl) != 0) {
        names_free(&nl);
        return 1;
    }

    for (size_t i = 0; i < nl.count; i++)
        printf("%s\n", nl.items[i]);

    names_free(&nl);
    return 0;
}
