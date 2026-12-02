#!/bin/bash
# Builds the RPM of PULSE (phase 11.3, ADR-0051) in a scratch folder, without touching ~/rpmbuild.
#
#     packaging/rpm/build-rpm.sh [--worktree] [--srpm] [--nocheck] [<output folder>]
#
#   --worktree  package the files of the working tree (committed or not) instead of the last commit
#   --srpm      build the source package only
#   --nocheck   skip the unit tests of the build (the spec's %check)
#   --nodeps    do not check that the BuildRequires are installed (a machine that builds anyway)
#
# The packages end up in <output folder> (default: dist/rpm). Needs `rpmbuild` and the BuildRequires of the spec
# (sudo dnf builddep packaging/rpm/pulse-player.spec).
set -euo pipefail

top="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
spec="$top/packaging/rpm/pulse-player.spec"
worktree=0
mode=-ba
rpmargs=()
out=""
for arg in "$@"; do
    case "$arg" in
        --worktree) worktree=1 ;;
        --srpm) mode=-bs ;;
        --nocheck) rpmargs+=(--without check) ;;
        --nodeps) rpmargs+=(--nodeps) ;;
        -*) echo "unknown option: $arg" >&2; exit 2 ;;
        *) out="$arg" ;;
    esac
done
out="${out:-$top/dist/rpm}"

name=$(awk '/^Name:/ {print $2}' "$spec")
version=$(awk '/^Version:/ {print $2}' "$spec")
cmake_version=$(sed -n 's/^ *VERSION \([0-9.]*\)$/\1/p' "$top/CMakeLists.txt" | head -1)
if [ "$version" != "$cmake_version" ]; then
    echo "the spec says $version but CMakeLists.txt says $cmake_version: align them" >&2
    exit 1
fi

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work"/{SOURCES,BUILD,RPMS,SRPMS,SPECS} "$out"

tarball="$work/SOURCES/$name-$version.tar.gz"
cd "$top"
if [ "$worktree" = 1 ]; then
    # tracked and untracked-but-not-ignored files, as they are now
    git ls-files -z --cached --others --exclude-standard \
        | tar --null -T - --transform "s,^,$name-$version/," -czf "$tarball"
else
    git archive --format=tar.gz --prefix="$name-$version/" -o "$tarball" HEAD
fi

rpmbuild "$mode" "${rpmargs[@]}" \
    --define "_topdir $work" \
    --define "_sourcedir $work/SOURCES" \
    "$spec"

find "$work/RPMS" "$work/SRPMS" -name '*.rpm' -exec cp -v {} "$out/" \;
