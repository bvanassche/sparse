/*
 * Preamble file-scope restricted typedefs and structs containing typeof must
 * preserve intra-TU identity across unrelated struct definitions and across
 * inline/struct/variable uses while isolating clones between TUs.
 */
struct sf13 {
	int x;
} __attribute__((designated_init));

static void tu2_13(void)
{
	tu_bw_t a = 0;
	struct unrelated2_13 {
		int z;
	};
	tu_bw_t b = take_bw13(a);
	struct tu_box13 box = { .val = 1, .bval = b };
	tu_bw_t c = ext_bw13;

	_Static_assert(sizeof(a) == sizeof(unsigned int), "tu2 bw");
	_Static_assert(sizeof(box.val) == sizeof(unsigned int), "tu2 box val");
	_Static_assert(sizeof(c) == sizeof(unsigned int), "tu2 ext");
	(void)(box.bval == c);
}

/*
 * check-name: inline-preamble-tag-struct-typeof
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-tag-struct-typeof.inc ./inline-preamble-tag-struct-typeof-tu1.inc $file
 */
