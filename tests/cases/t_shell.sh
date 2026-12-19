# tests/cases/t_shell.sh - mini-shell and redirection (T01-T05, T11, T12).
# Sourced by tests/test_suite.sh: REPO_ROOT, MINISHELL, WORK and lib.sh are set.

EXP="$REPO_ROOT/tests/expected"

# T01 (spec 7.1 #1): external commands run and the shell waits for each one
new_case_dir t01
run_sh "/bin/echo hi"
assert_eq T01 "/bin/echo hi prints hi" "hi" "$SH_OUT"
# Milliseconds (GNU date): with whole seconds a shell that did not wait could
# still see a difference of 1 when the start falls just before a second boundary.
before=$(date +%s%3N)
run_sh "sleep 1
date +%s%3N"
# date runs only after sleep has been reaped, so its time is at least 1 s later
if [ -n "$SH_OUT" ] && [ $((SH_OUT - before)) -ge 900 ] 2> /dev/null; then
    _lib_record PASS T01 "sleep 1 then date: shell waited about 1 s (>= 900 ms)"
else
    _lib_record FAIL T01 "sleep 1 then date: shell waited about 1 s (>= 900 ms)" \
        "start=$before date=$SH_OUT"
fi
run_sh "false"
assert_eq T01 "exit status of the child is returned (false -> 1)" "1" "$SH_RC"
run_sh "sh -c 'kill -9 \$\$'"
assert_eq T01 "child killed by SIGKILL gives 128+9" "137" "$SH_RC"

# T02 (spec 7.1 #2): > truncates, >> appends
new_case_dir t02
run_sh "echo test > out.txt
echo more >> out.txt"
assert_files_equal T02 "> then >> gives exactly the 2 lines" "$EXP/shell_append.txt" out.txt
assert_eq T02 "nothing printed on the terminal" "" "$SH_OUT"
run_sh "echo again > out.txt"
assert_eq T02 "> truncates an existing file" "again" "$(cat out.txt)"
run_sh "echo hi2>attached.txt"
assert_eq T02 "operator attached to the word (echo hi2>f)" "hi2" "$(cat attached.txt 2> /dev/null)"

# T03 (spec 7.1 #3): input redirection
new_case_dir t03
printf 'line one\nline two\n' > input.txt
run_sh "cat < input.txt"
assert_eq T03 "cat < input.txt prints the file" "$(cat input.txt)" "$SH_OUT"
run_sh "cat < nofile.txt
echo after"
assert_contains T03 "missing input file: error names the file" \
    "minishell: nofile.txt: No such file or directory" "$SH_ERR"
assert_eq T03 "missing input file: command skipped, shell continues" "after" "$SH_OUT"

# T04a (spec 7.1 #4): "> out 2>&1" sends both streams into the file
new_case_dir t04a
echo ok > ok.txt
run_sh "ls ok.txt missing.txt > out.txt 2>&1"
LC_ALL=C bash -c 'ls ok.txt missing.txt > ref.txt 2>&1'
assert_files_equal T04a "out.txt equals bash's result for the same line" ref.txt out.txt
assert_contains T04a "out.txt holds the error message" "missing.txt" "$(cat out.txt)"
assert_eq T04a "nothing on the terminal (stdout and stderr empty)" "" "$SH_OUT$SH_ERR"

# T04b (spec 7.1 #4): "2>&1 > out" copies the OLD stdout first
new_case_dir t04b
echo ok > ok.txt
run_sh "ls ok.txt missing.txt 2>&1 > out.txt"
assert_eq T04b "only ok.txt in out.txt" "ok.txt" "$(cat out.txt)"
assert_contains T04b "the error went to the shell's stdout" "missing.txt" "$SH_OUT"
assert_eq T04b "nothing on the shell's stderr" "" "$SH_ERR"

# T05 (spec 7.1 #5): redirection of descriptors other than 0, 1, 2
new_case_dir t05
run_sh "sh -c 'echo three >&3' 3> fd3.txt
sh -c 'echo nine >&9' 9>fd9.txt"
assert_eq T05 "3> fd3.txt receives what the child writes to fd 3" "three" "$(cat fd3.txt 2> /dev/null)"
assert_eq T05 "9>fd9.txt (attached form) receives fd 9" "nine" "$(cat fd9.txt 2> /dev/null)"
# 8>&- closes fd 8 for this run, so the result does not depend on the runner
run_sh "echo x 3>&8" 8>&-
assert_contains T05 "dup of a closed descriptor is reported" "minishell: 3>&8: " "$SH_ERR"
assert_eq T05 "dup failure: status 1" "1" "$SH_RC"

# T11: blank lines, syntax errors and unknown commands never stop the shell
new_case_dir t11
run_sh "

ls >
echo \"unclosed
> f
echo hi 2>&
cat <
nosuchcmd_xyz"
assert_eq T11 "exact error messages on stderr" "$(cat "$EXP/shell_errors.txt")" "$SH_ERR"
assert_eq T11 "nothing on stdout" "" "$SH_OUT"
assert_eq T11 "unknown command: status 127" "127" "$SH_RC"
check T11 "'> f' did not create f" test ! -e f
run_sh "ls >
echo alive"
assert_eq T11 "shell continues after a syntax error" "alive" "$SH_OUT"
run_sh "ls >"
assert_eq T11 "syntax error: status 2" "2" "$SH_RC"
run_sh "nosuchcmd_xyz

"
assert_eq T11 "blank lines keep the last status" "127" "$SH_RC"
echo data > plain.txt
run_sh "./plain.txt"
assert_eq T11 "file without execute permission: status 126" "126" "$SH_RC"
mkdir sub
run_sh "cd sub
pwd
cd a b
exit 7
echo unreachable"
# only the pwd line: "echo unreachable" after exit must never run
assert_eq T11 "cd changes the shell's own directory, exit stops the loop" \
    "$(pwd -P)/sub" "$SH_OUT"
assert_contains T11 "cd with 2 arguments is a usage error" "usage: cd" "$SH_ERR"
assert_eq T11 "exit 7 ends the shell with status 7" "7" "$SH_RC"
run_sh "exit abc
echo still here"
assert_eq T11 "exit abc: error, no exit" "still here" "$SH_OUT"
run_sh "ls > 2>&1
ls > 2> err.txt"
assert_eq T11 "operator instead of a file name is a syntax error" \
    "$(printf "minishell: syntax error: missing file name after '>'\nminishell: syntax error: missing file name after '>'")" "$SH_ERR"
check T11 "no file named 2 or err.txt was created" test ! -e 2 -a ! -e err.txt
run_sh "echo hi 10> o.txt"
assert_eq T11 "descriptor 10 is a syntax error (only 0-9)" \
    "minishell: syntax error: descriptor must be 0-9 in '10>'" "$SH_ERR"
check T11 "no o.txt was created for 10>" test ! -e o.txt
run_sh "echo hi > 2
cat 2"
assert_eq T11 "a file named 2 is still valid after >" "hi" "$SH_OUT"

# T12: quoting
new_case_dir t12
run_sh "echo \"a  b\" 'c d'"
assert_eq T12 "echo \"a  b\" 'c d' keeps the inner blanks" "a  b c d" "$SH_OUT"
run_sh "printf '[%s]' \"a  b\" 'c d'"
assert_eq T12 "the quoted words are exactly 2 arguments" "[a  b][c d]" "$SH_OUT"
run_sh "printf '[%s]' \"\" x"
assert_eq T12 "an empty quoted string is an argument" "[][x]" "$SH_OUT"
run_sh "echo 'a>b' \"c<d\""
assert_eq T12 "operators inside quotes are plain text" "a>b c<d" "$SH_OUT"
check T12 "no file was created by a quoted >" test ! -e b
