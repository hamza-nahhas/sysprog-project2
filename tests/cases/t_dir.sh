# tests/cases/t_dir.sh - myls and mydu (T06, T07, T13, T14).
# Sourced by tests/test_suite.sh: REPO_ROOT, MINISHELL, WORK and lib.sh are set.

EXP="$REPO_ROOT/tests/expected"

# make_file <path> <bytes>: a file of exactly <bytes> bytes ('0' characters)
make_file() {
    printf "%0${2}d" 0 > "$1"
}

# T06 (spec 7.1 #6): myls -F classifies with lstat and sorts in C byte order
new_case_dir t06
printf 'data\n' > file.txt
chmod 644 file.txt
printf '#!/bin/sh\necho run\n' > run.sh
chmod 755 run.sh
mkdir dir
ln -s file.txt link
printf 'x\n' > Zed.txt          # upper case sorts before lower case in C order
printf 'x\n' > .hidden          # names starting with '.' are not listed
run_sh "myls -F"
assert_eq T06 "myls -F: dir/ link@ run.sh*, sorted, hidden names omitted" \
    "$(cat "$EXP/dir_myls_F.txt")" "$SH_OUT"
run_sh "myls"
assert_eq T06 "myls without -F prints plain names" \
    "$(printf 'Zed.txt\ndir\nfile.txt\nlink\nrun.sh')" "$SH_OUT"
run_sh "myls missing_dir"
assert_contains T06 "missing directory: error names the path and operation" \
    "myls: missing_dir: opendir: No such file or directory" "$SH_ERR"
assert_eq T06 "missing directory: status 1" "1" "$SH_RC"

# T07 (spec 7.1 #7): totals without and with hard links
new_case_dir t07_plain
mkdir -p tree/a/b
make_file tree/top.txt 100
make_file tree/a/mid.txt 2500
make_file tree/a/b/low.txt 4096
expected_total=$((100 + 2500 + 4096))
run_sh "mydu tree"
assert_eq T07 "no hard links: mydu output" "$(cat "$EXP/dir_mydu_plain.txt")" "$SH_OUT"
assert_contains T07 "no hard links: total is the sum of the written sizes" \
    "mydu: total=$expected_total bytes" "$SH_OUT"
plain_out=$SH_OUT
run_sh "mydu -n tree"
assert_eq T07 "no hard links: mydu -n counts the same as mydu" \
    "$(printf '%s\n' "$plain_out" | sed 1d)" "$(printf '%s\n' "$SH_OUT" | sed 1d)"
assert_contains T07 "no hard links: hardlinks_skipped=0" "hardlinks_skipped=0" "$SH_OUT"

new_case_dir t07_links
mkdir -p tree/a tree/b
make_file tree/data.dat 3000
make_file tree/small.txt 300
ln tree/data.dat tree/a/data_link
ln tree/data.dat tree/b/data_link2
unique_total=$((3000 + 300))
all_names_total=$((unique_total + 2 * 3000))     # 2 extra names for data.dat
run_sh "mydu tree
mydu -n tree"
assert_eq T07 "hard links: mydu and mydu -n output" "$(cat "$EXP/dir_mydu_links.txt")" "$SH_OUT"
assert_contains T07 "hard links: mydu counts each inode once" \
    "mydu: total=$unique_total bytes" "$SH_OUT"
assert_contains T07 "hard links: mydu -n is larger by exactly the duplicates" \
    "mydu: total=$all_names_total bytes" "$SH_OUT"

# T13: a symlink loop is not followed
new_case_dir t13
mkdir -p tree/sub
make_file tree/sub/f.txt 10
ln -s .. tree/sub/loop
ln -s tree rootlink
run_sh "mydu tree"
assert_eq T13 "symlink loop: walk ends, the link is counted in symlinks_skipped" \
    "$(cat "$EXP/dir_mydu_loop.txt")" "$SH_OUT"
assert_eq T13 "symlink loop: status 0" "0" "$SH_RC"
run_sh "mydu rootlink"
assert_contains T13 "symlink root is not followed" "mydu: rootlink:" "$SH_ERR"
assert_eq T13 "symlink root: no report lines, status 1" "|1" "$SH_OUT|$SH_RC"

# T14: an unreadable subdirectory is an error, and the walk continues
if [ "$(id -u)" -eq 0 ]; then
    skip T14 "unreadable subdirectory gives errors=1" "running as root: chmod 000 does not stop root"
else
    new_case_dir t14
    mkdir -p tree/ok tree/locked
    make_file tree/ok/x.txt 3
    make_file tree/locked/y.txt 5
    chmod 000 tree/locked
    run_sh "mydu tree"
    chmod 755 tree/locked       # so the case directory can be removed
    assert_contains T14 "unreadable subdirectory: opendir error on stderr" \
        "mydu: tree/locked: opendir: Permission denied" "$SH_ERR"
    assert_eq T14 "unreadable subdirectory: errors=1, the readable file is still counted" \
        "$(cat "$EXP/dir_mydu_unreadable.txt")" "$SH_OUT"
    assert_eq T14 "unreadable subdirectory: status 1" "1" "$SH_RC"
fi
