#!/usr/bin/env bash
# experiments/e1_redirection.sh - E1 (RQ1, H4): does the order of redirections
# change where stdout and stderr go, and does minishell agree with bash?
#
# Every one of the 6 lines runs the same command, which writes one line to
# stdout and then one line to stderr in a fixed order:
#     sh -c 'echo OUTPUT-LINE; echo ERR >&2'
# A fixed order matters for ">f 2>f", where the result depends on which
# stream writes first (ls, for example, prints its error before its buffered
# output). Each line runs once in minishell and once in bash, each time in a
# fresh empty directory, and the files and terminal output are compared.
# Nothing is timed, so there are no repetitions: the result is deterministic.
#
# Usage: experiments/e1_redirection.sh   (from anywhere; builds minishell first)
# Writes: experiments/results/e1_redirection.csv and e1_redirection.md
set -u

EXP_DIR=$(cd "$(dirname "$0")" && pwd) || exit 1
REPO_ROOT=$(cd "$EXP_DIR/.." && pwd) || exit 1
MINISHELL="$REPO_ROOT/minishell"
WORKDIR="$EXP_DIR/work/e1"
RESULTS="$EXP_DIR/results"
CSV="$RESULTS/e1_redirection.csv"
MD="$RESULTS/e1_redirection.md"

if ! make -s -C "$REPO_ROOT"; then
    echo "e1: build failed" >&2
    exit 1
fi
command -v bash > /dev/null || { echo "e1: bash not found" >&2; exit 1; }

CMD="sh -c 'echo OUTPUT-LINE; echo ERR >&2'"
# id | redirections | pre-seed f with one line before the run (1 = yes)
CASES=(
    "1|>f 2>&1|0"
    "2|2>&1 >f|0"
    "3|2>e >o|0"
    "4|>>f 2>&1|1"
    "5|2>&1|0"
    "6|>f 2>f|0"
)

# One line, readable in a table: newlines shown as \n, "|" and "," escaped.
flat() {
    local s
    s=$(cat "$1" 2> /dev/null; printf x)    # the x keeps trailing newlines
    s=${s%x}
    s=${s//$'\n'/\\n}
    s=${s//|/\\|}
    printf '%s' "${s//,/;}"
}

# Where did a marker end up? Every place (terminal stream or file) whose
# content holds it; "overwritten in <file>" if only its tail survived.
target_of() {    # marker dir
    local marker=$1 dir=$2 places="" f
    grep -qF -e "$marker" "$dir/.term_out" 2> /dev/null && places="$places terminal-stdout"
    grep -qF -e "$marker" "$dir/.term_err" 2> /dev/null && places="$places terminal-stderr"
    for f in "$dir"/*; do
        [ -f "$f" ] || continue
        grep -qF -e "$marker" "$f" && places="$places $(basename "$f")"
    done
    # only the last 5 characters may survive an overwrite ("UT-LINE")
    if [ -z "$places" ] && [ ${#marker} -gt 5 ]; then
        for f in "$dir"/*; do
            [ -f "$f" ] || continue
            grep -qF -e "${marker: -5}" "$f" && places=" overwritten in $(basename "$f")"
        done
    fi
    printf '%s' "${places:- (lost)}" | sed 's/^ //'
}

# Files the run created or changed, as "name=contents" pairs.
files_of() {    # dir
    local out="" f
    for f in "$1"/*; do
        [ -f "$f" ] || continue
        out="$out $(basename "$f")=\"$(flat "$f")\""
    done
    printf '%s' "${out:- (none)}" | sed 's/^ //'
}

run_case() {    # shell_label shell_cmd dir line seed
    local dir=$3
    mkdir -p "$dir" || exit 1
    if [ "$5" = 1 ]; then
        echo "seed" > "$dir/f"
    fi
    # The line is fed on stdin, the way the tests run minishell; bash reads
    # its script from stdin the same way. stdout/stderr of the shell itself
    # are the "terminal" here; their files start with '.' so they are not
    # listed among the files created by the redirections.
    (cd "$dir" && printf '%s\n' "$4" | LC_ALL=C "$2" > .term_out 2> .term_err)
    echo $? > "$dir/.rc"
}

rm -rf "$WORKDIR"
mkdir -p "$WORKDIR" "$RESULTS" || exit 1
ENV_TXT=$(cd "$WORKDIR" && bash "$EXP_DIR/env.sh")

{
    printf '%s\n' "$ENV_TXT" | sed 's/^/# /'
    echo "# command: $CMD"
    echo "id,redirections,shell,stdout_target,stderr_target,files,terminal_stdout,terminal_stderr,status,same_as_bash"
} > "$CSV"

MD_ROWS=""
all_same=1
for c in "${CASES[@]}"; do
    IFS='|' read -r id redir seed <<< "$c"
    line="$CMD $redir"
    run_case minishell "$MINISHELL" "$WORKDIR/case$id/minishell" "$line" "$seed"
    run_case bash "bash" "$WORKDIR/case$id/bash" "$line" "$seed"

    # Same result = same files with the same bytes, same terminal output, same status.
    if diff -r "$WORKDIR/case$id/minishell" "$WORKDIR/case$id/bash" > /dev/null; then
        same=yes
    else
        same=NO
        all_same=0
    fi
    for sh in minishell bash; do
        d="$WORKDIR/case$id/$sh"
        printf '%s,%s,%s,%s,%s,%s,%s,%s,%s,%s\n' "$id" "$redir$([ "$seed" = 1 ] && echo ' (f pre-seeded)')" \
            "$sh" "$(target_of OUTPUT-LINE "$d")" "$(target_of ERR "$d")" "$(files_of "$d")" \
            "$(flat "$d/.term_out")" "$(flat "$d/.term_err")" "$(cat "$d/.rc")" "$same" >> "$CSV"
    done
    d="$WORKDIR/case$id/minishell"
    MD_ROWS="$MD_ROWS| $id | \`$redir\`$([ "$seed" = 1 ] && echo ' (f = "seed")') | $(target_of OUTPUT-LINE "$d") | $(target_of ERR "$d") | $(files_of "$d" | sed 's/|/\\|/g') | $same |
"
done

{
    echo "# E1: redirection order (minishell vs bash)"
    echo
    echo '```'
    printf '%s\n' "$ENV_TXT"
    echo '```'
    echo
    echo "Command on every line: \`$CMD\` followed by the redirections below."
    echo "Each line ran once in minishell and once in bash (\`LC_ALL=C\`, fresh directory each)."
    echo "\"Same as bash\" = identical files, identical terminal stdout/stderr and identical exit status."
    echo
    echo "| # | Redirections | stdout went to | stderr went to | Files after the run | Same as bash |"
    echo "|---|---|---|---|---|---|"
    printf '%s' "$MD_ROWS"
    echo
    if [ "$all_same" = 1 ]; then
        echo "Result: all 6 lines give exactly the same result in minishell and bash."
    else
        echo "Result: at least one line differs from bash (see the CSV for both shells)."
    fi
} > "$MD"

cat "$MD"
echo
echo "e1: results written to experiments/results/e1_redirection.{csv,md}"
[ "$all_same" = 1 ]
