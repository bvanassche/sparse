struct sf_e2 {
	int x;
} __attribute__((designated_init));

struct box_e2 b;
bw_e2 w;
td_e2 a;

_Static_assert(sizeof(b) == sizeof(long), "tu2 box");
_Static_assert(sizeof(w) == sizeof(unsigned long), "tu2 bw");
_Static_assert(sizeof(a) == sizeof(long), "tu2 td");

/*
 * check-name: preamble-tu0-inline-clone
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-tu0-inline-clone.inc $file
 */
