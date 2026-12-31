#!/bin/bash
# Keeps the notes true: AGENTS.md of the folders, and docs/context/ (by check-context.py).
#   check-notes.sh                      check everything
#   check-notes.sh stamp DIR|FILE...    the AGENTS.md of DIR, or a context file, was read and is true
set -Eeuo pipefail
export LC_ALL=C
cd "$(git -C "$(dirname -- "${BASH_SOURCE[0]}")" rev-parse --show-toplevel)"
mapfile -t FILES < <(git ls-files -co --exclude-standard | while IFS= read -r f; do if [[ -f $f ]]; then printf '%s\n' "$f"; fi; done)
declare -A OWNED=()
NOTES=() fail=0
# Reports one fault; the check goes on and fails at the end.
bad() { printf 'FAIL %s\n' "$*"; fail=1; }
for f in "${FILES[@]}"; do
    if [[ /$f == */AGENTS.md ]]; then NOTES+=("$f"); fi
    [[ $f != *.md ]] || continue
    d=$(dirname "$f")
    while [[ $d != . && ! -f $d/AGENTS.md ]]; do d=$(dirname "$d"); done
    OWNED[$d]+=$f$'\n'
done
# A short number made from the content of all files a note is about.
stamp_of() { printf '%s' "${OWNED[$1]:-}" | sort | while IFS= read -r f; do [[ -z $f ]] || sha256sum "$f"; done | sha256sum | cut -c1-12; }
if [[ ${1:-} == stamp ]]; then
    shift
    context=()
    for d in "$@"; do
        d=${d%/}
        if [[ $d == *docs/context/*.md ]]; then context+=("$d"); continue; fi
        [[ -f $d/AGENTS.md ]] || { echo "no $d/AGENTS.md" >&2; exit 1; }
        sed -i '/^Verified: /d' "$d/AGENTS.md"
        printf 'Verified: %s\n' "$(stamp_of "$d")" >> "$d/AGENTS.md"
    done
    exec scripts/check-context.py stamp "${context[@]}"
fi
for n in "${NOTES[@]}"; do
    d=$(dirname "$n"); lines=$(wc -l < "$n")
    if [[ $d == . ]]; then ((lines <= 120)) || bad "$n: $lines lines (limit 120)"; continue; fi
    ((lines <= 60)) || bad "$n: $lines lines (limit 60)"
    for h in 'How it works' 'Files' 'Do not' 'Done when' 'Traps'; do grep -qx "## $h" "$n" || bad "$n: missing '## $h'"; done
    # What stands before the colon exists: `NAME.cpp`, or `NAME` for a .cpp and .h of that name.
    while IFS= read -r p; do [[ -e $d/$p ]] || compgen -G "$d/$p.*" >/dev/null || bad "$n lists '$p', which does not exist"; done \
        < <(awk '/^## /{on=($0=="## Files")} on' "$n" | sed -n 's/^- \(`[^:]*`\):.*/\1/p' | grep -o '`[^`]*`' | tr -d '`')
    # Every file of the folder has its job written down, by its name or, for NAME.cpp and NAME.h together, as `NAME`.
    listed=$(awk '/^## /{on=($0=="## Files")} on' "$n")
    while IFS= read -r p; do
        [[ -z $p || $p == */CMakeLists.txt ]] && continue
        rest=${p#"$d"/}; name=${rest%%/*}
        [[ $listed == *"\`$name\`"* || $listed == *"\`${name%.*}\`"* || $listed == *"\`$name/\`"* ]] || bad "$n does not say what $name is for"
    done < <(printf '%s' "${OWNED[$d]:-}")
    [[ $(sed -n 's/^Verified: //p' "$n") == "$(stamp_of "$d")" ]] \
        || bad "STALE $d: files changed. Read $n and 'git diff $d', correct the notes, then stamp $d"
done
dup=$(for n in "${NOTES[@]}"; do { grep -vE '^(#|Verified:|Rules for|\|)' "$n" || true; } | awk 'length >= 50' | sort -u; done | sort | uniq -d)
[[ -z $dup ]] || bad "written twice (keep it only in the higher folder):"$'\n'"$dup"
scripts/check-context.py || fail=1
((fail == 0)) && echo "notes: ok"
