/*
 * Cloning preamble typeof types in TU0 via clone_preamble_typeof_type() must
 * not emit spurious "warning: unreplaced symbol" diagnostics on TU0 locals
 * or parameters.
 */
struct sf9 {
	int x;
} __attribute__((address_space(1)));

_Static_assert(sizeof(r9_t) == sizeof(unsigned short), "tu1");

/*
 * check-name: preamble-tu0-typeof-no-unreplaced
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla -include ./preamble-tu0-typeof-no-unreplaced.inc ./preamble-tu0-typeof-no-unreplaced-tu0.inc $file
 */
