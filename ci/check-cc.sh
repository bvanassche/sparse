#!/bin/bash

set -euo pipefail

scriptdir="$(dirname "$0")"
rootdir="$(cd "$scriptdir/.." && pwd)"
cd "$rootdir"

read -r -a sparse_cmd <<< "${SPARSE:-./sparse}"
if [ "${#sparse_cmd[@]}" -eq 0 ]; then
	sparse_cmd=(./sparse)
fi
arch="$(uname -m)"
read -r -a cc_cmd <<< "${CC:-gcc}"
if [ "${#cc_cmd[@]}" -eq 0 ]; then
	cc_cmd=(gcc)
fi

c23_constexpr_supported() {
	"${cc_cmd[@]}" -std=c23 -fsyntax-only -x c - <<'EOF' >/dev/null 2>&1
constexpr auto x = 1;
constexpr typeof(nullptr) p = nullptr;
constexpr bool b = true;
static_assert(x == 1 && !p && b);
EOF
}

c23_bitint_x86_64_supported() {
	case "$arch" in
	x86_64|amd64)
		;;
	*)
		return 1
		;;
	esac

	"${cc_cmd[@]}" -std=c23 -fsyntax-only -x c - <<'EOF' >/dev/null 2>&1
#if !defined(__x86_64__) || !defined(__LP64__)
#error non-x86_64-lp64
#endif
_Static_assert(__BITINT_MAXWIDTH__ >= 128, "need 128-bit _BitInt");
constexpr _BitInt(8) c = 1wb;
_BitInt(128) b = 0x1'00000000'00000000wb;
EOF
}

sparse_targets_x86_64_lp64() {
	"${sparse_cmd[@]}" -Wsparse-error - <<'EOF' >/dev/null 2>&1
#if !defined(__x86_64__) || !defined(__LP64__)
#error non-x86_64-lp64
#endif
EOF
}

run_sparse_test() {
	local file="$1"
	local -a flags=(-Wsparse-error -std=c23)

	if [ "$file" = "validation/c23-bitint.c" ] &&
	   ! sparse_targets_x86_64_lp64; then
		flags+=(--arch=x86_64)
	fi

	echo "  CHECK   ${sparse_cmd[*]} ${flags[*]} $file"
	"${sparse_cmd[@]}" "${flags[@]}" "$file"
}

run_cc_test() {
	local probe="$1"
	local file="$2"
	local reason="$3"

	if ! "$probe"; then
		echo "  SKIP    ${cc_cmd[*]} -fsyntax-only -std=c23 $file ($reason)"
		return 0
	fi

	echo "  CHECK   ${cc_cmd[*]} -fsyntax-only -std=c23 $file"
	"${cc_cmd[@]}" -fsyntax-only -std=c23 "$file"
}

run_sparse_test validation/c23-constexpr.c
run_sparse_test validation/c23-bitint.c

if ! command -v "${cc_cmd[0]}" >/dev/null 2>&1; then
	echo "  SKIP    ${cc_cmd[*]} (not found)"
	exit 0
fi

run_cc_test c23_constexpr_supported validation/c23-constexpr.c \
	"C23 constexpr/auto/nullptr unsupported"
run_cc_test c23_bitint_x86_64_supported validation/c23-bitint.c \
	"x86-64 C23 _BitInt(128) unsupported"
