#!/usr/bin/env bash
# doc/build_report.sh - assembles doc/Project_Report.md from the PART blocks of
# the section files (CONTRACT section 10) in the order of spec section 9, then
# converts it to doc/Project_Report.pdf with pandoc + weasyprint.
#
# A part runs from its marker <!-- PART:name --> to the next marker or the end
# of the file. If a part starts with a "### title" line, that title becomes the
# numbered subsection heading; otherwise a default title is used.
#
# Usage: bash doc/build_report.sh [--md-only]
set -eu

DOC=$(cd "$(dirname "$0")" && pwd)
SEC="$DOC/sections"
OUT="$DOC/Project_Report.md"
PDF="$DOC/Project_Report.pdf"
REPO_URL="https://github.com/hamza-nahhas/sysprog-project2"

for f in 00_common.md s1_shell.md s2_dir.md s3_fileops.md; do
    [ -f "$SEC/$f" ] || { echo "build_report: $SEC/$f is missing" >&2; exit 1; }
done

# part <file> <name>: prints the part, or fails if the marker is missing.
# Chart paths are written relative to doc/sections; the report lives in doc/.
# A "**Table N.** ..." line becomes a pandoc table caption ("Table: ..."), so
# the caption is part of the table and never stays alone at the end of a page.
part() {
    if ! grep -q "<!-- PART:$2 -->" "$SEC/$1"; then
        echo "build_report: $1 has no PART:$2" >&2
        exit 1
    fi
    awk -v want="$2" '
        /^<!-- PART:[a-z]+ -->$/ { inside = ($0 == "<!-- PART:" want " -->"); next }
        inside' "$SEC/$1" |
        sed -e 's#](\.\./charts/#](charts/#g' -e 's/^\*\*Table \([0-9][0-9]*\)\.\*\*/Table: **Table \1.**/'
}

# sub <number> <default title> <file> <name>: a numbered ### subsection.
sub() {
    local text first
    text=$(part "$3" "$4")
    first=$(printf '%s\n' "$text" | sed -n '/[^[:space:]]/{p;q}')
    if [ "${first#\#\#\# }" != "$first" ]; then
        printf '### %s %s\n' "$1" "${first#\#\#\# }"
        printf '%s\n' "$text" | awk -v f="$first" 'done || $0 != f { print; next } { done = 1 }'
    else
        printf '### %s %s\n\n%s\n' "$1" "$2" "$text"
    fi
    echo
}

# body <file> <name>: a part placed directly under a ## heading.
body() {
    part "$1" "$2"
    echo
}

{
    cat <<'EOF'
---
title: "Custom Mini-Shell and File System Analysis Tool"
subtitle: "System Programming, Term Project 2 (2026-2027), Sakarya University, Software Engineering"
lang: en
---

| Student | Number | GitHub | Module |
|---|---|---|---|
| Obada Smaisem | B221202558 | USM279 | mini-shell and redirection (S1) |
| Ahmet Oğan | B231202030 | AhmtOgn | directory and inode analysis (S2) |
| Hamza Nahhas | B231202552 | hamza-nahhas | file operations and benchmark (S3) |

EOF
    echo "Repository: <$REPO_URL>"
    echo

    echo "## 1 Problem definition and objective"; echo
    body 00_common.md intro

    echo "## 2 Technical background"; echo
    sub 2.1 "Mini-shell" s1_shell.md background
    sub 2.2 "Directories and inodes" s2_dir.md background
    sub 2.3 "File operations" s3_fileops.md background

    echo "## 3 System architecture"; echo
    body 00_common.md architecture

    echo "## 4 Design decisions"; echo
    sub 4.1 "Mini-shell" s1_shell.md design
    sub 4.2 "Directory and inode analysis" s2_dir.md design
    sub 4.3 "File operations and benchmark" s3_fileops.md design

    echo "## 5 Experimental method"; echo
    body 00_common.md questions
    sub 5.0 "Environment" 00_common.md environment
    sub 5.1 "E1" s1_shell.md method
    sub 5.2 "E2 and E3" s2_dir.md method
    sub 5.3 "E4" s3_fileops.md method

    echo "## 6 Results"; echo
    sub 6.1 "E1: redirection order" s1_shell.md results
    sub 6.2 "E2 and E3: traversal and inode tracking" s2_dir.md results
    sub 6.3 "E4: copy performance" s3_fileops.md results
    sub 6.4 "Tests" 00_common.md tests

    echo "## 7 Discussion"; echo
    sub 7.1 "Redirection" s1_shell.md discussion
    sub 7.2 "Directories and inodes" s2_dir.md discussion
    sub 7.3 "Copy performance" s3_fileops.md discussion

    echo "## 8 Conclusion and future work"; echo
    body 00_common.md conclusion

    if git -C "$DOC/.." rev-parse --git-dir > /dev/null 2>&1; then
        printf '*Repository %s; commits per author when this report was built: %s.*\n' "$REPO_URL" \
            "$(git -C "$DOC/.." shortlog -sn HEAD | awk '{n=$1; $1=""; sub(/^ /, ""); printf "%s%s %d", sep, $0, n; sep=", "}')"
    fi
} > "$OUT"
echo "written: $OUT"

if [ "${1:-}" = "--md-only" ]; then
    exit 0
fi
command -v pandoc > /dev/null || { echo "build_report: pandoc is missing" >&2; exit 1; }
(cd "$DOC" && pandoc Project_Report.md -f markdown+lists_without_preceding_blankline -s \
    -o Project_Report.pdf --pdf-engine=weasyprint --css report.css --resource-path=.)
echo "written: $PDF"
if command -v pdfinfo > /dev/null; then
    pdfinfo "$PDF" | awk '/^Pages:/ { print "pages: " $2; if ($2 > 10) print "build_report: more than 10 pages" > "/dev/stderr" }'
fi
