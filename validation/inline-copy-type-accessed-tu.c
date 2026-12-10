/*
 * Duplicating types in inline.c:copy_type() must not alias preamble
 * type_accessed_syms lists; accesses recorded while examining a copied type
 * in TU1 must not leak onto the preamble template and trigger spurious
 * evaluation of unreferenced inline helpers in TU2.
 */
enum ef : unsigned char { EF_A = 1 } __attribute__((aligned(16)));

static inline int h_bad_in_tu2(void)
{
	int *p = 1;
	return *p;
}

int tu2(void)
{
	return (int)sizeof(char[outer()]);
}

/*
 * check-name: inline-copy-type-accessed-tu
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla -include ./inline-copy-type-accessed-tu.inc ./inline-copy-type-accessed-tu-tu1.inc $file
 */
