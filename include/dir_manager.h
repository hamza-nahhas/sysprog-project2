#ifndef DIR_MANAGER_H
#define DIR_MANAGER_H

#include <stddef.h>

typedef struct {
    unsigned long long total_bytes;       /* sum of st_size of counted regular files  */
    long files;                           /* regular files counted                    */
    long dirs;                            /* directories visited, root included       */
    long hardlinks_skipped;               /* regular files skipped: (dev,ino) seen    */
    long symlinks_skipped;                /* symbolic links seen and NOT followed     */
    long errors;                          /* opendir/readdir/lstat failures           */
} du_result_t;

/* Built-ins (signature = builtin_fn). */
int dm_myls(int argc, char *argv[]);   /* myls [-F] [directory]   default "."      */
int dm_mydu(int argc, char *argv[]);   /* mydu [-n] [directory]   -n = no tracking */

/* Iterative traversal used by mydu. track_inodes = 1 normally, 0 for -n.
 * Directory (dev,ino) tracking is ALWAYS on (cycle safety); the root's pair is
 * inserted first. Returns -1 (after printing the error) if lstat(root) fails, the
 * root is not a directory (a symlink root is NOT followed), or opendir(root)
 * fails. Errors below the root are counted, reported and not fatal; returns 0. */
int  dm_du_compute(const char *root, int track_inodes, du_result_t *out);

/* bytes -> "512 B", "12.06 KiB", "3.50 MiB", "1.20 GiB" (1024-based, 2 decimals). */
void dm_format_size(unsigned long long bytes, char *buf, size_t len);

#endif /* DIR_MANAGER_H */
