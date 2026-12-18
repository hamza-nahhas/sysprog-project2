# tests/cases/t_fileops.sh - file and link operations, benchmark (T08-T10, T15).
# Sourced by tests/test_suite.sh: REPO_ROOT, MINISHELL, WORK and lib.sh are set.

EXP="$REPO_ROOT/tests/expected"

# T08 (spec 7.1 #8): hard link, symbolic link, readlink
new_case_dir t08
echo "hello" > a.txt
run_sh "mylink a.txt b.txt"
assert_eq T08 "mylink prints the shared inode and links=2" \
    "mylink: b.txt -> inode $(stat -c %i a.txt) (links=2)" "$SH_OUT"
assert_eq T08 "hard link has the same inode as the source" \
    "$(stat -c %i a.txt)" "$(stat -c %i b.txt 2> /dev/null)"
run_sh "mysymlink a.txt l
myreadlink l
mysymlink /no/such/target dangling
myreadlink dangling"
assert_eq T08 "mysymlink/myreadlink output (also a dangling link)" \
    "$(cat "$EXP/fileops_links.txt")" "$SH_OUT"
assert_eq T08 "symlink target matches readlink(1)" "a.txt" "$(readlink l)"
run_sh "mylink a.txt b.txt"
assert_contains T08 "existing target: error names the path, status 1" \
    "mylink: b.txt: link: File exists" "$SH_ERR"
assert_eq T08 "existing target: status 1" "1" "$SH_RC"

# T09 (spec 7.1 #8): permissions and umask
new_case_dir t09
umask 022
: > f.txt
run_sh "mychmod 640 f.txt
myumask 077"
assert_eq T09 "mychmod 640 and myumask 077 output" \
    "$(cat "$EXP/fileops_modes.txt")" "$SH_OUT"
assert_eq T09 "stat(1) shows mode 640 after mychmod" "640" "$(stat -c %a f.txt)"
assert_eq T09 "file created under umask 077 has mode 600" \
    "600" "$(stat -c %a umask_demo.txt 2> /dev/null)"
run_sh "myumask 077"
assert_eq T09 "myumask on an existing file fails (O_EXCL), status 1" "1" "$SH_RC"
run_sh "mychmod 8 f.txt"
assert_contains T09 "invalid octal mode is a usage error" "usage: mychmod" "$SH_ERR"
assert_eq T09 "invalid octal mode: status 2" "2" "$SH_RC"
# built-ins run in a forked child, so a mask set by one command is gone in the next
run_sh "myumask 027 one.txt
myumask 077 two.txt"
assert_contains T09 "mask does not persist to the next command (old=0022 again)" \
    "myumask: old=0022 new=0077" "$SH_OUT"

# T10 (spec 7.1 #9): unlink while a descriptor is open
new_case_dir t10
head -c 5000 /dev/zero | tr '\0' 'x' > data.txt
run_sh "myunlink -k data.txt"
# the descriptor number depends on what the environment has open; compare the rest
assert_eq T10 "UNLINK_DEMO lines (name gone, nlink=0, 5000 bytes still readable)" \
    "$(cat "$EXP/fileops_unlink.txt")" "$(printf '%s\n' "$SH_OUT" | sed 's/fd=[0-9][0-9]*/fd=N/')"
check T10 "data.txt no longer exists" test ! -e data.txt
echo "tmp" > plain.txt
run_sh "myunlink plain.txt"
assert_eq T10 "plain myunlink removes the name" "myunlink: removed plain.txt" "$SH_OUT"
check T10 "plain.txt no longer exists" test ! -e plain.txt
echo "real" > real.txt
ln -s real.txt sym
run_sh "myunlink -k sym"
assert_eq T10 "-k refuses a symlink (status 1), target untouched" "1 real" "$SH_RC $(cat real.txt)"

# T15 (spec 7.1 #10): copy benchmark on a small generated file
new_case_dir t15
head -c 307200 /dev/urandom > src.bin
run_sh "mycat_bench src.bin dst"
assert_eq T15 "10 BENCH lines, all verify=OK" \
    "$(cat "$EXP/fileops_bench.txt")" "$SH_OUT"
ok=0
for t in A B128 B1024 B8192 B65536 C D128 D1024 D8192 D65536; do
    cmp -s src.bin "dst.$t" && ok=$((ok + 1))
done
assert_eq T15 "cmp(1) agrees for all 10 targets" "10" "$ok"
# a hard link is the same file under another name: refused before any unlink
ln src.bin same.bin
run_sh "mycat_bench -m A src.bin same.bin"
assert_eq T15 "target = source (hard link) is refused, status 1" "1" "$SH_RC"
assert_eq T15 "refused run leaves the source intact" "307200" "$(stat -c %s src.bin)"
# a copy that fails still prints its line: always 10 lines, in the same order
run_sh "mycat_bench src.bin nodir/dst"
assert_eq T15 "failed copies: one bytes=-1 verify=FAIL line each, status 1" \
    "10 1" "$(printf '%s\n' "$SH_OUT" | grep -c ' bytes=-1 target=nodir/dst\.[A-D0-9]* verify=FAIL$') $SH_RC"
assert_eq T15 "failed copies keep the configuration order" \
    "$(cut -d' ' -f2,3 "$EXP/fileops_bench.txt")" "$(printf '%s\n' "$SH_OUT" | cut -d' ' -f2,3)"
if [ -x /usr/bin/time ]; then
    printf '%s\n' "mycat_bench -m B -b 8192 src.bin one.bin" |
        LC_ALL=C timeout 30 /usr/bin/time -f "%e %U %S" -o t.txt "$MINISHELL" > one.out 2>&1
    rc=$?
    assert_eq T15 "timed run exits with status 0" "0" "$rc"
    # a non-zero status would add a "Command exited ..." line, so exactly one line
    recorded=no
    if [ "$(wc -l < t.txt)" -eq 1 ] &&
        grep -Eq '^[0-9]+\.[0-9]+ [0-9]+\.[0-9]+ [0-9]+\.[0-9]+$' t.txt; then
        recorded=yes
    fi
    assert_eq T15 "/usr/bin/time recorded one line: real user sys" "yes" "$recorded"
    check T15 "-m B -b 8192 copy is identical (cmp)" cmp -s src.bin one.bin
    assert_contains T15 "-m prints verify=SKIP" "verify=SKIP" "$(cat one.out)"
else
    skip T15 "/usr/bin/time recording" "/usr/bin/time not installed"
fi
