#!/usr/bin/env bash
# experiments/e2_traversal.sh - experiment E2 (RQ2): time of the iterative mydu
# walk against the number of files (depth 5) and against the depth (10 000 files),
# plus one tree with 3 unreadable directories (CONTRACT section 9).
# Writes experiments/results/e2_traversal.csv (every run) and e2_traversal.md (means).
set -eu

REPO_ROOT=$(cd "$(dirname "$0")/.." && pwd)
MINISHELL="$REPO_ROOT/minishell"
WORKDIR="$REPO_ROOT/experiments/work/e2"
RESULTS="$REPO_ROOT/experiments/results"
CSV="$RESULTS/e2_traversal.csv"
MD="$RESULTS/e2_traversal.md"
REPS=3
# /usr/bin/time resolves 0.01 s, so each run walks the tree WALKS times and the
# time is divided by WALKS.
WALKS=10

case "$REPO_ROOT" in
    /mnt/*) echo "e2_traversal: run it on the Linux file system (under ~), not in $REPO_ROOT" >&2; exit 1 ;;
esac
if [ ! -x /usr/bin/time ]; then
    echo "e2_traversal: /usr/bin/time is missing (sudo apt install time)" >&2
    exit 1
fi
if [ "$(id -u)" -eq 0 ]; then
    echo "e2_traversal: do not run as root (root can read chmod 000 directories)" >&2
    exit 1
fi
make -s -C "$REPO_ROOT"

# Gives the permissions back first, or rm could not empty the locked directories.
cleanup() {
    chmod -R u+rwx "$WORKDIR" 2> /dev/null || true
    rm -rf "$WORKDIR"
}
trap cleanup EXIT
cleanup
mkdir -p "$WORKDIR" "$RESULTS"
cd "$WORKDIR"

field() {    # field <name> <text>: the value of name=<value>
    printf '%s\n' "$2" | sed -n "s/.*$1=\([0-9]*\).*/\1/p" | head -n 1
}

{
    "$REPO_ROOT/experiments/env.sh" | sed 's/^/# /'
    echo "# $REPS timed runs per tree after 1 discarded warm-up run; each run is one minishell with $WALKS x mydu"
    echo "# time: /usr/bin/time -f \"%e %U %S\" ./minishell < cmdfile (real user sys, seconds, for all walks of the run)"
    echo "series,files,depth,run,walks,real_s,user_s,sys_s,counted_files,dirs,errors,total_bytes"
} > "$CSV"

# measure <series> <files> <depth>: builds the tree, checks every walk, times it
measure() {
    local series=$1 files=$2 depth=$3 want_dirs want_total errors=0 status=0 run real user sys line ok i rc
    line=$("$REPO_ROOT/experiments/gen_tree.sh" tree "$files" "$depth")
    want_dirs=$(field dirs "$line")
    want_total=$(field unique "$line")
    if [ "$series" = unreadable ]; then
        for i in 0 1 2; do
            mkdir "tree/locked$i"
            echo hidden > "tree/locked$i/file"
            chmod 000 "tree/locked$i"
        done
        want_dirs=$((want_dirs + 3))    # found, so counted in dirs, but not readable
        errors=3
        status=1
    fi
    for _ in $(seq 1 "$WALKS"); do
        echo "mydu tree"
    done > cmd.txt

    for run in 0 $(seq 1 "$REPS"); do
        rc=0
        /usr/bin/time -q -f "%e %U %S" -o time.txt "$MINISHELL" < cmd.txt > out.txt 2> err.txt || rc=$?
        # a wrong result must stop the experiment, not end up in the table
        ok=$(grep -c "^mydu: files=$files dirs=$want_dirs hardlinks_skipped=0 symlinks_skipped=0 errors=$errors\$" out.txt || true)
        if [ "$rc" -ne "$status" ] || [ "$ok" -ne "$WALKS" ] ||
            [ "$(grep -c "^mydu: total=$want_total bytes" out.txt || true)" -ne "$WALKS" ] ||
            [ "$(wc -l < err.txt)" -ne $((errors * WALKS)) ]; then
            echo "e2_traversal: unexpected mydu result for files=$files depth=$depth:" >&2
            head -n 5 out.txt err.txt >&2
            exit 1
        fi
        if [ "$run" -eq 0 ]; then
            continue
        fi
        read -r real user sys < time.txt
        echo "$series,$files,$depth,$run,$WALKS,$real,$user,$sys,$files,$want_dirs,$errors,$want_total" >> "$CSV"
        echo "E2 $series files=$files depth=$depth run $run: real=$real user=$user sys=$sys ($WALKS walks)"
    done
    if [ "$series" = unreadable ]; then
        chmod 755 tree/locked?
    fi
    rm -rf tree
}

for n in 1000 10000 50000 100000; do
    measure files "$n" 5
done
for d in 1 10 50 200; do
    measure depth 10000 "$d"
done
measure unreadable 1000 5

{
    echo "# E2 traversal time (Table 3)"
    echo
    echo '```'
    "$REPO_ROOT/experiments/env.sh"
    echo '```'
    echo
    echo "Seconds per walk: each run's time is divided by its $WALKS walks; mean, min and max are over the $REPS runs."
    echo "Every walk was checked: files, dirs, errors and total bytes equal the values known from the generator."
    echo
    echo "| Series | Files | Depth | real run 1 | real run 2 | real run 3 | real mean | real min | real max | user mean | sys mean | us per file | dirs | errors |"
    echo "|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|"
    grep -v '^#' "$CSV" | tail -n +2 | awk -F, '
        { key = $1 "," $2 "," $3
          if (!(key in n)) order[++k] = key
          t = $6 / $5
          n[key]++; run[key, n[key]] = t; r[key] += t
          if (n[key] == 1 || t < lo[key]) lo[key] = t
          if (n[key] == 1 || t > hi[key]) hi[key] = t
          u[key] += $7 / $5; s[key] += $8 / $5; dirs[key] = $10; err[key] = $11 }
        END { for (i = 1; i <= k; i++) { key = order[i]; split(key, f, ",")
                printf "| %s | %d | %d | %.4f | %.4f | %.4f | %.4f | %.4f | %.4f | %.4f | %.4f | %.2f | %d | %d |\n",
                       f[1], f[2], f[3], run[key, 1], run[key, 2], run[key, 3],
                       r[key] / n[key], lo[key], hi[key], u[key] / n[key], s[key] / n[key],
                       r[key] / n[key] / f[2] * 1e6, dirs[key], err[key] } }'
} > "$MD"
echo "written: $CSV $MD"
