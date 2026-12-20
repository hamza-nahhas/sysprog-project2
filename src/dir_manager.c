/* dir_manager.c - directory listing (myls) and recursive size analysis with
 * inode tracking (mydu) (Student 2). */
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
        fprintf(stderr, "myls: %s: opendir: %s\n", path, strerror(errno));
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
                fprintf(stderr, "myls: %s: readdir: %s\n", path, strerror(errno));
                rc = -1;
            }
            break;
        }
        if (de->d_name[0] == '.')
            continue;               /* hidden names, as ls does by default */

        char *copy = strdup(de->d_name);
        if (copy == NULL || names_push(nl, copy) != 0) {
            fprintf(stderr, "myls: %s: %s: %s\n", path,
                    copy == NULL ? "strdup" : "realloc", strerror(errno));
            free(copy);
            rc = -1;
            break;
        }
    }

    if (closedir(d) != 0) {
        fprintf(stderr, "myls: %s: closedir: %s\n", path, strerror(errno));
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
                fprintf(stderr, "myls: %s: malloc: %s\n", nl.items[i], strerror(errno));
                status = 1;
            } else if (lstat(full, &st) != 0) {
                fprintf(stderr, "myls: %s: lstat: %s\n", full, strerror(errno));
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

/* ---------------------------------------------------------------------------
 * mydu
 * ------------------------------------------------------------------------- */

/* A (st_dev, st_ino) pair names one file uniquely on the whole system:
 * inode numbers are only unique inside one file system, so st_ino alone
 * could confuse two different files on two different mounts. */
typedef struct {
    dev_t dev;
    ino_t ino;
} inode_key_t;

/* Unsorted growing array. Lookup is a linear search, O(n) per call, so a
 * walk that stores n inodes costs O(n^2) comparisons in the worst case.
 * That is fine here because only directories and files with st_nlink > 1
 * are stored; a hash table would be the next step for huge trees. */
typedef struct {
    inode_key_t *items;
    size_t       count;
    size_t       cap;
} inode_set_t;

static void inode_set_free(inode_set_t *s)
{
    free(s->items);
    s->items = NULL;
    s->count = s->cap = 0;
}

static int inode_set_contains(const inode_set_t *s, dev_t dev, ino_t ino)
{
    for (size_t i = 0; i < s->count; i++)
        if (s->items[i].ino == ino && s->items[i].dev == dev)
            return 1;
    return 0;
}

/* Returns 0, or -1 if realloc failed (the set is unchanged then). */
static int inode_set_insert(inode_set_t *s, dev_t dev, ino_t ino)
{
    if (s->count == s->cap) {
        size_t ncap = s->cap ? s->cap * 2 : 64;
        inode_key_t *tmp = realloc(s->items, ncap * sizeof *tmp);
        if (tmp == NULL)
            return -1;
        s->items = tmp;
        s->cap = ncap;
    }
    s->items[s->count].dev = dev;
    s->items[s->count].ino = ino;
    s->count++;
    return 0;
}

/* Stack of malloc'ed directory paths still to visit. An explicit stack
 * instead of recursion: depth is limited by memory, not by the call stack,
 * and no DIR* has to stay open while a subdirectory is being read. */
typedef struct {
    char  **items;
    size_t  count;
    size_t  cap;
} path_stack_t;

/* Takes ownership of path on success; on failure the caller still owns it. */
static int path_push(path_stack_t *st, char *path)
{
    if (st->count == st->cap) {
        size_t ncap = st->cap ? st->cap * 2 : 32;
        char **tmp = realloc(st->items, ncap * sizeof *tmp);
        if (tmp == NULL)
            return -1;
        st->items = tmp;
        st->cap = ncap;
    }
    st->items[st->count++] = path;
    return 0;
}

/* Returns the top path (caller frees it), or NULL when the stack is empty. */
static char *path_pop(path_stack_t *st)
{
    return st->count ? st->items[--st->count] : NULL;
}

static void path_stack_free(path_stack_t *st)
{
    for (size_t i = 0; i < st->count; i++)
        free(st->items[i]);
    free(st->items);
    st->items = NULL;
    st->count = st->cap = 0;
}

typedef struct {
    int           track_inodes;
    inode_set_t   dirs_seen;
    inode_set_t   files_seen;
    path_stack_t  todo;
    du_result_t  *out;
} du_walk_t;

static void du_report(du_walk_t *w, const char *path, const char *op, int err)
{
    fprintf(stderr, "mydu: %s: %s: %s\n", path, op, strerror(err));
    w->out->errors++;
}

/* Classifies one child that is already lstat'ed. full is malloc'ed; it is
 * pushed (ownership moves to the stack) or freed here. Returns -1 only when
 * memory runs out. */
static int du_visit_child(du_walk_t *w, char *full, const struct stat *st)
{
    du_result_t *out = w->out;

    if (S_ISLNK(st->st_mode)) {
        /* Never followed: a link to ".." or to "/" would loop or leave the
         * tree, and the target's bytes belong to the target's own tree. */
        out->symlinks_skipped++;
    } else if (S_ISREG(st->st_mode)) {
        /* With st_nlink == 1 no other name can lead here again, so only
         * files with more links need to be remembered. */
        int multi = w->track_inodes && st->st_nlink > 1;
        if (multi && inode_set_contains(&w->files_seen, st->st_dev, st->st_ino)) {
            out->hardlinks_skipped++;   /* same data already counted */
        } else {
            if (multi && inode_set_insert(&w->files_seen, st->st_dev, st->st_ino) != 0) {
                free(full);
                return -1;
            }
            out->total_bytes += (unsigned long long)st->st_size;
            out->files++;
        }
    } else if (S_ISDIR(st->st_mode)) {
        /* Directories are always tracked, even with -n: a bind mount can
         * make a directory appear inside itself and the walk would not end. */
        if (!inode_set_contains(&w->dirs_seen, st->st_dev, st->st_ino)) {
            if (inode_set_insert(&w->dirs_seen, st->st_dev, st->st_ino) != 0 ||
                path_push(&w->todo, full) != 0) {
                free(full);
                return -1;
            }
            out->dirs++;
            return 0;           /* the stack owns full now */
        }
    }
    /* sockets, FIFOs and device files hold no data bytes: ignored */
    free(full);
    return 0;
}

/* Reads every entry of the open directory d, then closes it. Subdirectories
 * are only pushed, not opened, so the caller opens the next one after this
 * closedir(): at most one DIR* is open during the whole walk. Returns -1
 * only when memory runs out. */
static int du_scan_dir(du_walk_t *w, const char *path, DIR *d)
{
    int rc = 0;

    for (;;) {
        /* NULL means end of directory or an error; errno tells which. */
        errno = 0;
        struct dirent *de = readdir(d);
        if (de == NULL) {
            if (errno != 0)
                du_report(w, path, "readdir", errno);
            break;
        }
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;

        char *full = join_path(path, de->d_name);
        if (full == NULL) {
            rc = -1;
            break;
        }
        /* lstat, not stat: a symlink must be seen as a link so it can be
         * skipped; stat would silently follow it. d_type is not POSIX. */
        struct stat st;
        if (lstat(full, &st) != 0) {
            du_report(w, full, "lstat", errno);
            free(full);
            continue;
        }
        if (du_visit_child(w, full, &st) != 0) {
            rc = -1;
            break;
        }
    }

    if (closedir(d) != 0)
        du_report(w, path, "closedir", errno);
    return rc;
}

int dm_du_compute(const char *root, int track_inodes, du_result_t *out)
{
    du_walk_t w;
    struct stat st;

    memset(out, 0, sizeof *out);
    memset(&w, 0, sizeof w);
    w.track_inodes = track_inodes;
    w.out = out;

    if (lstat(root, &st) != 0) {
        fprintf(stderr, "mydu: %s: lstat: %s\n", root, strerror(errno));
        return -1;
    }
    if (S_ISLNK(st.st_mode)) {
        fprintf(stderr, "mydu: %s: is a symbolic link (not followed)\n", root);
        return -1;
    }
    if (!S_ISDIR(st.st_mode)) {
        fprintf(stderr, "mydu: %s: %s\n", root, strerror(ENOTDIR));
        return -1;
    }
    DIR *d = opendir(root);
    if (d == NULL) {
        fprintf(stderr, "mydu: %s: opendir: %s\n", root, strerror(errno));
        return -1;
    }

    int rc = 0;
    if (inode_set_insert(&w.dirs_seen, st.st_dev, st.st_ino) != 0) {
        closedir(d);
        rc = -1;
    } else {
        out->dirs = 1;
        rc = du_scan_dir(&w, root, d);     /* closes d */
    }

    char *path;
    while (rc == 0 && (path = path_pop(&w.todo)) != NULL) {
        d = opendir(path);
        if (d == NULL)
            du_report(&w, path, "opendir", errno);
        else
            rc = du_scan_dir(&w, path, d);
        free(path);
    }

    if (rc != 0)
        fprintf(stderr, "mydu: %s: %s\n", root, strerror(ENOMEM));
    path_stack_free(&w.todo);
    inode_set_free(&w.dirs_seen);
    inode_set_free(&w.files_seen);
    return rc;
}

int dm_mydu(int argc, char *argv[])
{
    int track = 1;
    const char *dir = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-n") == 0) {
            track = 0;
        } else if (argv[i][0] == '-' || dir != NULL) {
            fprintf(stderr, "usage: mydu [-n] [directory]\n");
            return 2;
        } else {
            dir = argv[i];
        }
    }
    if (dir == NULL)
        dir = ".";

    du_result_t r;
    if (dm_du_compute(dir, track, &r) != 0)
        return 1;               /* the error is already printed */

    char human[32];
    dm_format_size(r.total_bytes, human, sizeof human);
    printf("mydu: path=%s mode=%s\n", dir, track ? "inode-tracking" : "no-tracking");
    printf("mydu: files=%ld dirs=%ld hardlinks_skipped=%ld symlinks_skipped=%ld errors=%ld\n",
           r.files, r.dirs, r.hardlinks_skipped, r.symlinks_skipped, r.errors);
    printf("mydu: total=%llu bytes (%s)\n", r.total_bytes, human);
    return r.errors ? 1 : 0;
}
