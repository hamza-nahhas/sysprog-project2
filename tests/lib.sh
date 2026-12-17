# tests/lib.sh - helpers for the test case files (sourced by tests/test_suite.sh).
#
# Every assertion appends one line "<status>|<id>|<description>|<detail>" to
# $WORK/.results. The suite runs each case file in a subshell, so a file can
# change directory or variables without affecting the next one; a file is the
# results' only channel back to the runner.

SH_OUT=""
SH_ERR=""
SH_RC=0

# One-line, shortened form of a value for the failure detail.
_lib_flat() {
    local s=${1//$'\n'/\\n}
    if [ ${#s} -gt 160 ]; then
        s="${s:0:160}..."
    fi
    printf '%s' "$s"
}

# A record is one line with "|" between fields: newlines and "|" inside a
# field would break the table, so they are replaced.
_lib_field() {
    local s=${1//$'\n'/\\n}
    printf '%s' "${s//|//}"
}

_lib_record() {    # status id description [detail]
    printf '%s|%s|%s|%s\n' "$1" "$(_lib_field "$2")" "$(_lib_field "$3")" \
        "$(_lib_field "${4:-}")" >> "$WORK/.results"
}

# run_sh "<commands, one per line>"
# Feeds the commands to minishell in the current directory. The timeout keeps
# a hanging shell from blocking the whole suite (exit status 124 then).
run_sh() {
    local out err
    out=$(mktemp "$WORK/.out.XXXXXX") || return 1
    err=$(mktemp "$WORK/.err.XXXXXX") || return 1
    printf '%s\n' "$1" | LC_ALL=C timeout 30 "$MINISHELL" > "$out" 2> "$err"
    SH_RC=$?
    SH_OUT=$(cat "$out")
    SH_ERR=$(cat "$err")
    rm -f "$out" "$err"
}

# check "<id>" "<description>" <command...>
check() {
    local id=$1 desc=$2
    shift 2
    if "$@" > /dev/null 2>&1; then
        _lib_record PASS "$id" "$desc"
    else
        _lib_record FAIL "$id" "$desc" "command failed: $*"
    fi
}

assert_eq() {
    if [ "$3" = "$4" ]; then
        _lib_record PASS "$1" "$2"
    else
        _lib_record FAIL "$1" "$2" "expected [$(_lib_flat "$3")] got [$(_lib_flat "$4")]"
    fi
}

assert_contains() {
    case $4 in
        *"$3"*) _lib_record PASS "$1" "$2" ;;
        *) _lib_record FAIL "$1" "$2" "[$(_lib_flat "$3")] not found in [$(_lib_flat "$4")]" ;;
    esac
}

assert_files_equal() {
    if cmp -s "$3" "$4"; then
        _lib_record PASS "$1" "$2"
    else
        _lib_record FAIL "$1" "$2" "files differ: $3 $4"
    fi
}

# new_case_dir <name>: a fresh, empty directory for one scenario.
# A reused name may still hold a chmod 000 directory, so permissions come back first.
new_case_dir() {
    local name=${1:?new_case_dir: name required}
    chmod -R u+rwx "${WORK:?}/$name" 2> /dev/null
    rm -rf "${WORK:?}/$name"
    mkdir -p "$WORK/$name" && cd "$WORK/$name" || exit 1
}

skip() {
    _lib_record SKIP "$1" "$2" "${3:-}"
}
