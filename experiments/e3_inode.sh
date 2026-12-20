#!/usr/bin/env bash
# experiments/e3_inode.sh - experiment E3 (RQ3, H3): mydu with and without inode
# tracking on trees of 1000 files (depth 4) where 0, 10 or 50 percent of the files
# have a second hard link. Compared with the generator's totals and with find.
# Not timed, so one run per tree is enough.
# Writes experiments/results/e3_inode.csv and e3_inode.md.
set -eu

REPO_ROOT=$(cd "$(dirname "$0")/.." && pwd)
MINISHELL="$REPO_ROOT/minishell"
WORKDIR="$REPO_ROOT/experiments/work/e3"
RESULTS="$REPO_ROOT/experiments/results"
CSV="$RESULTS/e3_inode.csv"
MD="$RESULTS/e3_inode.md"

case "$REPO_ROOT" in
    /mnt/*) echo "e3_inode: run it on the Linux file system (under ~), not in $REPO_ROOT" >&2; exit 1 ;;
esac
make -s -C "$REPO_ROOT"
rm -rf "$WORKDIR"
trap 'rm -rf "$WORKDIR"' EXIT
mkdir -p "$WORKDIR" "$RESULTS"
cd "$WORKDIR"

field() {    # field <name> <text>: the value of name=<value>
    printf '%s\n' "$2" | sed -n "s/.*$1=\([0-9]*\).*/\1/p" | head -n 1
}

{
    "$REPO_ROOT/experiments/env.sh" | sed 's/^/# /'
    echo "# trees: 1000 files, depth 4; bytes; reference = unique regular-file bytes from find (CONTRACT section 9)"
    echo "hardlink_percent,links,expected_unique,expected_duplicated,mydu,mydu_n,find_reference,hardlinks_skipped,difference,inflation_percent,check"
} > "$CSV"

bad=0
for p in 0 10 50; do
    tree="tree$p"
    gen=$("$REPO_ROOT/experiments/gen_tree.sh" "$tree" 1000 4 "$p")
    links=$(field links "$gen")
    unique=$(field unique "$gen")
    duplicated=$(field duplicated "$gen")
    tracked=$(echo "mydu $tree" | "$MINISHELL")
    untracked=$(echo "mydu -n $tree" | "$MINISHELL")
    total=$(field total "$tracked")
    total_n=$(field total "$untracked")
    skipped=$(field hardlinks_skipped "$tracked")
    ref=$(find "$tree" -type f -printf '%D:%i %s\n' | sort -u | awk '{s+=$2} END{print s+0}')
    diff=$((total_n - total))
    percent=$(awk -v d="$diff" -v t="$total" 'BEGIN { printf "%.2f", 100 * d / t }')
    check=OK
    if [ "$total" -ne "$unique" ] || [ "$total" -ne "$ref" ] ||
        [ "$total_n" -ne "$duplicated" ] || [ "$skipped" -ne "$links" ]; then
        check=MISMATCH
        bad=1
    fi
    echo "$p,$links,$unique,$duplicated,$total,$total_n,$ref,$skipped,$diff,$percent,$check" >> "$CSV"
    echo "E3 $p%: mydu=$total mydu -n=$total_n find=$ref difference=$diff (+$percent%) $check"
done

{
    echo "# E3 effect of inode tracking (Table 4)"
    echo
    echo '```'
    "$REPO_ROOT/experiments/env.sh"
    echo '```'
    echo
    echo "Trees of 1000 files, depth 4; sizes in bytes. Check OK: mydu = generator's unique total = find reference,"
    echo "mydu -n = generator's duplicated total, and hardlinks_skipped = number of extra links."
    echo
    echo "| Files with a 2nd link | Extra links | Expected unique | find reference | mydu | Expected duplicated | mydu -n | Difference | Inflation | Check |"
    echo "|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|"
    grep -v '^#' "$CSV" | tail -n +2 |
        awk -F, '{ printf "| %s %% | %s | %s | %s | %s | %s | %s | %s | %s %% | %s |\n", $1, $2, $3, $7, $5, $4, $6, $9, $10, $11 }'
} > "$MD"
echo "written: $CSV $MD"
exit "$bad"
