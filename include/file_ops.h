#ifndef FILE_OPS_H
#define FILE_OPS_H

/* Built-ins (signature = builtin_fn). */
int fo_mylink(int argc, char *argv[]);      /* mylink source target       link()     */
int fo_mysymlink(int argc, char *argv[]);   /* mysymlink target link_name symlink()  */
int fo_myreadlink(int argc, char *argv[]);  /* myreadlink link_name       readlink() */
int fo_mychmod(int argc, char *argv[]);     /* mychmod mode file          chmod(), mode in octal */
int fo_myumask(int argc, char *argv[]);     /* myumask mask [file]        umask() demo */
int fo_myunlink(int argc, char *argv[]);    /* myunlink [-k] file         unlink(); -k = open-fd demo */

#endif /* FILE_OPS_H */
