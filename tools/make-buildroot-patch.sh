#!/bin/sh
# Writes the Buildroot side of the project (everything under board/) as one patch file.
# Run it after every change in board/, so the patch and the directory stay the same.
set -eu
cd "$(dirname "$0")/.."
out=stillhere-buildroot.patch

if [ -n "$(git status --porcelain -- board)" ]; then
    echo "board/ has changes that are not committed: commit them first." >&2
    exit 1
fi

cat > "$out" <<'EOF'
StillHere: the Buildroot side of the project as one patch.

Base: the Buildroot package of the course, rpi-buildroot-2026.08 (Buildroot 2026.08 with the
course's Raspberry Pi 5 files). No file of that tree is changed. StillHere adds its files as an
external tree (BR2_EXTERNAL), and this patch holds exactly that tree: the board/ directory of
https://github.com/CohenShirel/StillHere.

The repository already contains these files, so nothing has to be applied there. To get board/
from the patch alone, run "patch -p1 < stillhere-buildroot.patch" in the top directory of the
StillHere sources (not inside the Buildroot tree), then build as board/README.md says.

EOF

# Git's empty tree: a diff against it shows every file as a new file.
empty_tree=$(git hash-object -t tree /dev/null)
git diff "$empty_tree" HEAD -- board >> "$out"
echo "wrote $out ($(grep -c '^diff --git' "$out") files)"
