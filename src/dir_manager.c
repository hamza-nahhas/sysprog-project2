#include "dir_manager.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* Returns a malloc'ed "dir/name" (no double slash when dir already ends in
 * '/'), or NULL with errno set. */
static char *join_path(const char *dir, const char *name)
{
    size_t dl = strlen(dir);
    size_t nl = strlen(name);
    int need_slash = (dl > 0 && dir[dl - 1] != '/');
    char *p = malloc(dl + (size_t)need_slash + nl + 1);
    if (p == NULL)
        return NULL;
    memcpy(p, dir, dl);
    if (need_slash)
        p[dl++] = '/';
    memcpy(p + dl, name, nl + 1);
    return p;
}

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

static int cmp_names(const void *a, const void *b)
{
    /* strcmp gives plain C byte order, independent of the locale */
    return strcmp(*(char *const *)a, *(char *const *)b);
}

/* -F suffix. lstat, not stat: a symlink must show '@' as itself, not the type
 * of whatever it points to (and a dangling link must not be an error). */
static const char *type_suffix(const struct stat *st)
{
    if (S_ISLNK(st->st_mode))
        return "@";
    if (S_ISDIR(st->st_mode))
        return "/";
    if (S_ISREG(st->st_mode) && (st->st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)))
        return "*";
    return "";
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

    name_list_t nl = { NULL, 0, 0 };
    if (read_visible_names(dir, &nl) != 0) {
        names_free(&nl);
        return 1;
    }

    qsort(nl.items, nl.count, sizeof nl.items[0], cmp_names);

    int status = 0;
    for (size_t i = 0; i < nl.count; i++) {
        const char *suffix = "";
        if (classify) {
            /* An entry that cannot be lstat'ed is still listed, just without
             * a suffix, and the command reports failure at the end. */
            char *full = join_path(dir, nl.items[i]);
            struct stat st;
            if (full == NULL) {
                fprintf(stderr, "myls: %s: %s\n", nl.items[i], strerror(errno));
                status = 1;
            } else if (lstat(full, &st) != 0) {
                fprintf(stderr, "myls: %s: %s\n", full, strerror(errno));
                status = 1;
            } else {
                suffix = type_suffix(&st);
            }
            free(full);
        }
        printf("%s%s\n", nl.items[i], suffix);
    }

    names_free(&nl);
    return status;
}

void dm_format_size(unsigned long long bytes, char *buf, size_t len)
{
    static const char *const units[] = { "KiB", "MiB", "GiB", "TiB", "PiB", "EiB" };
    const size_t nunits = sizeof units / sizeof units[0];

    if (buf == NULL || len == 0)
        return;
    if (bytes < 1024) {
        /* below 1 KiB the exact integer is clearer than "0.50 KiB" */
        snprintf(buf, len, "%llu B", bytes);
        return;
    }

    double value = (double)bytes / 1024.0;
    size_t u = 0;
    while (value >= 1024.0 && u + 1 < nunits) {
        value /= 1024.0;
        u++;
    }
    snprintf(buf, len, "%.2f %s", value, units[u]);
}
