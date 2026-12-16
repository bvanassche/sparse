struct sf_e3 {
	int x;
} __attribute__((designated_init));

_Static_assert(sizeof(fn_self(0)) == sizeof(long), "tu2 self");
void fn_comp();
void (*fp_e3)(long) = fn_comp;

/*
 * check-name: preamble-fn-refresh-tu
 * check-command: sparse -std=gnu11 -Wno-decl -include preamble-fn-refresh-tu.inc preamble-fn-refresh-tu1.inc $file
 */
