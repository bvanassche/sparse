/*
 * Redeclared -include preamble inline functions referencing forward-declared
 * C23 fixed-type enums must not be prematurely evaluated before the main TU
 * completes the enum with late attributes.
 */
enum ef : unsigned char {
	A = 1,
} __attribute__((aligned(16)));

int caller(void)
{
	return check_sz() + check_type_sz() + check_al() +
	       check_off() + check_ptr() + g.e;
}

int (*take_ool(void))(void)
{
	return wrap_ool();
}

/*
 * check-name: extern-redecl-include-c23-inline
 * check-command: sparse -std=gnu23 -Wno-decl -include ./extern-redecl-include-c23-inline.inc $file
 */
