#!/usr/bin/env bash
# experiments/gen_tree.sh <dir> <files> <depth> [hardlink_percent]
# Builds a reproducible test tree for E2 and E3: a chain of <depth> nested
# directories (dir/d0/d1/...), with the files spread evenly over the levels.
# File i has 100 + (i * 37) % 1900 bytes, so the totals are known in advance.
# hardlink_percent of the files get one extra hard link in the next level.
# Prints: files=<n> dirs=<n> links=<n> unique=<bytes> duplicated=<bytes>
# python3 does the work because a bash loop is too slow for 100 000 files.
set -eu

if [ $# -lt 3 ] || [ $# -gt 4 ]; then
    echo "usage: experiments/gen_tree.sh <dir> <files> <depth> [hardlink_percent]" >&2
    exit 2
fi

exec python3 - "$1" "$2" "$3" "${4:-0}" <<'PY'
import os
import sys

root = sys.argv[1]
files, depth, percent = (int(a) for a in sys.argv[2:5])
if files < 0 or depth < 1 or not 0 <= percent <= 100:
    sys.exit("gen_tree: need files >= 0, depth >= 1, 0 <= hardlink_percent <= 100")
if percent > 0 and depth < 2:
    sys.exit("gen_tree: hard links need depth >= 2 (the link goes to another directory)")

try:
    os.makedirs(root)  # must be new: never mixes with an old tree
except OSError as e:
    sys.exit("gen_tree: %s: %s" % (root, e.strerror))
levels = []
path = root
for level in range(depth):
    path = os.path.join(path, "d%d" % level)
    os.mkdir(path)
    levels.append(path)

unique = duplicated = links = 0
for i in range(files):
    size = 100 + (i * 37) % 1900
    name = os.path.join(levels[i % depth], "f%d" % i)
    with open(name, "wb") as f:
        f.write(b"x" * size)
    unique += size
    duplicated += size
    if i * percent % 100 < percent:  # spreads the links evenly over the files
        os.link(name, os.path.join(levels[(i + 1) % depth], "h%d" % i))
        links += 1
        duplicated += size

# dirs includes the root, like the dirs= field of mydu
print("files=%d dirs=%d links=%d unique=%d duplicated=%d"
      % (files, depth + 1, links, unique, duplicated))
PY
