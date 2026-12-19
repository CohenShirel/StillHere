#!/bin/sh
# One-time setup on the VM (Oracle Linux 10). Safe to run again.
set -eu
cd "$(dirname "$0")/.."
git rev-parse --git-dir >/dev/null 2>&1 || { echo "Run 'git init -b main' in the project folder first."; exit 1; }
export PATH="$HOME/.local/bin:$PATH"   # where pip --user puts clang-format

echo "== local-only files"
if [ -f .private-exclude ]; then
    cp .private-exclude .git/info/exclude
    echo "   installed .git/info/exclude"
fi

echo "== git hooks"
git config core.hooksPath .githooks
echo "   pre-commit and commit-msg are active"

echo "== tools"
missing=""
for t in gcc make git jq file cppcheck; do
    command -v "$t" >/dev/null 2>&1 || missing="$missing $t"
done
python3 -m pip --version >/dev/null 2>&1 || missing="$missing python3-pip"
# gcc's sanitizer runtimes are separate packages on Oracle Linux (needed by make asan / make tsan)
for lib in libasan libubsan libtsan; do
    rpm -q "$lib" >/dev/null 2>&1 || missing="$missing $lib"
done
if [ -n "$missing" ]; then
    echo "   missing:$missing"
    echo "   install:  sudo dnf install -y oracle-epel-release-el10 && sudo dnf install -y$missing"
fi

# clang-format is pinned to one version (same as CI) so the format check never disagrees.
want=20.1.8
have=$(clang-format --version 2>/dev/null | sed -n 's/.*version \([0-9.]*\).*/\1/p')
if [ "$have" != "$want" ]; then
    echo "   clang-format $have -> installing $want with pip (user install)"
    python3 -m pip install --user --quiet "clang-format==$want"
    grep -q '.local/bin' ~/.bashrc || echo 'export PATH="$HOME/.local/bin:$PATH"' >> ~/.bashrc
fi

# compile_commands.json for VS Code (make compdb): bear if present, otherwise compiledb from pip
if ! command -v bear >/dev/null 2>&1 && ! command -v compiledb >/dev/null 2>&1; then
    echo "   compiledb -> installing with pip (user install)"
    python3 -m pip install --user --quiet compiledb
fi

echo "== local config"
[ -f config.mk ] || { cp config.mk.example config.mk; echo "   created config.mk - edit BR_OUTPUT and PI_HOST"; }

echo "== check"
make --no-print-directory check
echo "done."
