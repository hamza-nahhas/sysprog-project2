#!/usr/bin/env bash
# tests/test_suite.sh - builds minishell and runs the scenario tests T01-T15
# in a temporary directory. Usage: tests/test_suite.sh [--save]
#   --save  also writes the result table to doc/test_results.txt
# Exit status: 0 if nothing failed, 1 otherwise, 2 on a usage error.
set -u

SAVE=0
case "${1:-}" in
    "") ;;
    --save) SAVE=1 ;;
    *) echo "usage: tests/test_suite.sh [--save]" >&2; exit 2 ;;
esac
if [ $# -gt 1 ]; then
    echo "usage: tests/test_suite.sh [--save]" >&2
    exit 2
fi

REPO_ROOT=$(cd "$(dirname "$0")/.." && pwd) || exit 1
MINISHELL="$REPO_ROOT/minishell"

if ! make -s -C "$REPO_ROOT"; then
    echo "test_suite: build failed" >&2
    exit 1
fi

WORK=$(mktemp -d "${TMPDIR:-/tmp}/minishell_tests.XXXXXX") || exit 1
WORK=$(cd "$WORK" && pwd) || exit 1    # absolute: case files cd around
# T14 removes permissions inside $WORK; give them back so rm -rf can delete everything.
cleanup() {
    chmod -R u+rwx "$WORK" 2> /dev/null
    rm -rf "$WORK"
}
trap cleanup EXIT
trap 'exit 130' INT TERM
export REPO_ROOT MINISHELL WORK
: > "$WORK/.results"

# shellcheck source=tests/lib.sh
. "$REPO_ROOT/tests/lib.sh"

for f in t_shell.sh t_dir.sh t_fileops.sh; do
    path="$REPO_ROOT/tests/cases/$f"
    if [ ! -f "$path" ]; then
        _lib_record FAIL "-" "tests/cases/$f is missing"
        continue
    fi
    # A subshell per file: an exit or a failed cd inside it cannot stop the suite.
    # The marker is written whatever the status of the file's last command;
    # it is missing only if the file exited early.
    # shellcheck disable=SC1090
    ( cd "$WORK" || exit 1; . "$path"; : > "$WORK/.done_$f" )
    if [ ! -e "$WORK/.done_$f" ]; then
        _lib_record FAIL "-" "tests/cases/$f stopped before its end"
    fi
done
cd "$REPO_ROOT" || exit 1

table() {
    local status id desc detail pass=0 fail=0 skipped=0
    echo "minishell test suite - $(date '+%Y-%m-%d %H:%M') - $(uname -sr)"
    printf '%-5s %-6s %s\n' "ID" "RESULT" "SCENARIO"
    while IFS='|' read -r status id desc detail; do
        printf '%-5s %-6s %s\n' "$id" "$status" "$desc"
        case $status in
            PASS) pass=$((pass + 1)) ;;
            FAIL)
                fail=$((fail + 1))
                if [ -n "$detail" ]; then
                    printf '%13s%s\n' "" "$detail"
                fi
                ;;
            SKIP) skipped=$((skipped + 1)); printf '%13s%s\n' "" "skipped: $detail" ;;
        esac
    done < "$WORK/.results"
    echo "Total: $((pass + fail + skipped))  PASS: $pass  FAIL: $fail  SKIP: $skipped"
}

table | tee "$WORK/.table"
if [ "$SAVE" -eq 1 ]; then
    mkdir -p "$REPO_ROOT/doc"
    cp "$WORK/.table" "$REPO_ROOT/doc/test_results.txt"
    echo "saved: doc/test_results.txt"
fi
if grep -q '^FAIL|' "$WORK/.results"; then
    exit 1
fi
exit 0
