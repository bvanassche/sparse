struct sf {
	int a;
} __attribute__((packed));

_Static_assert(sizeof(bw_t) == 8, "tu1 bw_t");
_Static_assert(sizeof(struct box) == 8, "tu1 box");

/*
 * check-name: preamble-tu0-expr-static-assert
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-tu0-expr-static-assert.inc $file
 */
