#!/usr/bin/env bash
# experiments/e4_bench.sh - experiment E4 (H1, H2): copy time of methods A-D and
# buffer sizes 128 B .. 64 KiB on a 20 MiB random file, timed from outside with
# /usr/bin/time around one minishell run per copy (CONTRACT section 9).
# Writes experiments/results/e4_bench.csv (every run) and e4_bench.md (means).
set -eu

REPO_ROOT=$(cd "$(dirname "$0")/.." && pwd)
MINISHELL="$REPO_ROOT/minishell"
WORKDIR="$REPO_ROOT/experiments/work/e4"
RESULTS="$REPO_ROOT/experiments/results"
CSV="$RESULTS/e4_bench.csv"
MD="$RESULTS/e4_bench.md"
SIZE=$((20 * 1024 * 1024))
REPS=3
# /usr/bin/time resolves 0.01 s and a buffered copy of 20 MiB from the page cache
# takes about that long, so each cmdfile copies COPIES times and the time is
# divided by COPIES. Method A (about 15 s per copy) needs only one copy.
COPIES=10
CONFIGS="A B128 B1024 B8192 B65536 C D128 D1024 D8192 D65536"

case "$REPO_ROOT" in
    /mnt/*) echo "e4_bench: run it on the Linux file system (under ~), not in $REPO_ROOT" >&2; exit 1 ;;
esac
if [ ! -x /usr/bin/time ]; then
    echo "e4_bench: /usr/bin/time is missing (sudo apt install time)" >&2
    exit 1
fi
make -s -C "$REPO_ROOT"
mkdir -p "$WORKDIR" "$RESULTS"
cd "$WORKDIR"

# The source is generated once and kept (gitignored), so reruns copy the same bytes.
if [ ! -f src.bin ] || [ "$(stat -c %s src.bin)" -ne "$SIZE" ]; then
    head -c "$SIZE" /dev/urandom > src.bin
fi

{
    "$REPO_ROOT/experiments/env.sh" | sed 's/^/# /'
    echo "# source: src.bin, $SIZE bytes of random data; $REPS timed runs per configuration after 1 discarded warm-up run"
    echo "# time: /usr/bin/time -f \"%e %U %S\" ./minishell < cmdfile (real user sys, seconds, for all copies of the run)"
    echo "method,buf,run,copies,real_s,user_s,sys_s,cmp"
} > "$CSV"

for cfg in $CONFIGS; do
    method=${cfg:0:1}
    buf=${cfg:1}
    if [ -z "$buf" ]; then
        line="mycat_bench -m $method src.bin dst.$cfg.bin"
        buf=1    # A and C move one byte per call
    else
        line="mycat_bench -m $method -b $buf src.bin dst.$cfg.bin"
    fi
    copies=$COPIES
    if [ "$method" = A ]; then
        copies=1
    fi
    for _ in $(seq 1 "$copies"); do
        echo "$line"
    done > "cmd.$cfg.txt"
    for run in 0 $(seq 1 "$REPS"); do
        /usr/bin/time -f "%e %U %S" -o time.txt "$MINISHELL" < "cmd.$cfg.txt" > out.txt 2> err.txt
        if [ "$(grep -c "verify=SKIP" out.txt)" -ne "$copies" ]; then
            echo "e4_bench: $cfg failed:" >&2
            cat err.txt >&2
            exit 1
        fi
        # mycat_bench -m does not verify (so the timing covers only the copy); cmp does it here
        if [ "$(stat -c %s "dst.$cfg.bin")" -eq "$SIZE" ] && cmp -s src.bin "dst.$cfg.bin"; then
            same=identical
        else
            same=DIFFERENT
        fi
        rm -f "dst.$cfg.bin"
        if [ "$run" -eq 0 ]; then
            continue
        fi
        read -r real user sys < <(tail -n 1 time.txt)
        echo "$method,$buf,$run,$copies,$real,$user,$sys,$same" >> "$CSV"
        echo "E4 $cfg run $run: $copies copies, real=$real user=$user sys=$sys cmp=$same"
    done
done

{
    echo "# E4 copy benchmark (Table 5)"
    echo
    echo '```'
    "$REPO_ROOT/experiments/env.sh"
    echo '```'
    echo
    echo "Seconds per copy of the 20 MiB random file. Each run's time is divided by its number of copies;"
    echo "mean, min and max are over the $REPS runs. cmp: size and content of every target compared with the source."
    echo
    echo "| Method | Buffer (B) | Copies per run | real run 1 | real run 2 | real run 3 | real mean | real min | real max | user mean | sys mean | cmp |"
    echo "|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|"
    grep -v '^#' "$CSV" | tail -n +2 | awk -F, '
        { key = $1 "," $2
          if (!(key in n)) order[++k] = key
          t = $5 / $4
          n[key]++; c[key] = $4; run[key, n[key]] = t; r[key] += t
          if (n[key] == 1 || t < lo[key]) lo[key] = t
          if (n[key] == 1 || t > hi[key]) hi[key] = t
          u[key] += $6 / $4; s[key] += $7 / $4
          if ($8 != "identical") bad[key] = 1 }
        END { for (i = 1; i <= k; i++) { key = order[i]; split(key, f, ",")
                printf "| %s | %s | %d | %.4f | %.4f | %.4f | %.4f | %.4f | %.4f | %.4f | %.4f | %s |\n",
                       f[1], f[2], c[key], run[key, 1], run[key, 2], run[key, 3],
                       r[key] / n[key], lo[key], hi[key], u[key] / n[key], s[key] / n[key],
                       (key in bad) ? "DIFFERENT" : "identical" } }'
} > "$MD"
echo "written: $CSV $MD"
