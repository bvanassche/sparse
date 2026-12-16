struct sf2 {
	int x;
} __attribute__((designated_init));

struct box b;
_Static_assert(sizeof(b) == sizeof(long), "tu1 box == long");

/*
 * check-name: preamble-tu0-fn-ret-refresh
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-tu0-fn-ret-refresh.inc $file
 */
