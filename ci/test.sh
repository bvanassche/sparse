#!/bin/bash

set -euo pipefail

scriptdir="$(dirname "$0")"
rootdir="$(cd "$scriptdir/.." && pwd)"
cd "$rootdir"

make check

if [ -x ./sparsec ] && [ -x ./sparse-llvm ] &&
   command -v "${LLVM_CONFIG:-llvm-config}" >/dev/null 2>&1 &&
   [ -x "$("${LLVM_CONFIG:-llvm-config}" --bindir)/llc" ]; then
	tmpdir="$(mktemp -d)"
	trap 'rm -rf "$tmpdir"' EXIT
	cat >"$tmpdir/in with space.c" <<'EOF'
_Static_assert(sizeof(FOO) == 12, "FOO must keep spaces");
int fn_ok(void) { return 0; }
EOF
	./sparsec -Wno-decl -DFOO='"hello world"' -c -o "$tmpdir/out with space.o" "$tmpdir/in with space.c"
	test -s "$tmpdir/out with space.o"
fi
