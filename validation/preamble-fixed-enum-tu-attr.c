/*
 * Opaque fixed-underlying-type preamble enums must be treated as TU-dependent
 * in preamble typeof typedefs and inline functions when a later TU adds
 * aligned(16) or __attribute__((bitwise)).
 */
enum __attribute__((aligned(16))) E7a : unsigned int {
	E7A_0 = 0,
};
enum __attribute__((bitwise)) E7b : unsigned int;

_Static_assert(_Alignof(enum E7a) == 16, "align 16");
_Static_assert(sizeof(raw7a_t) == sizeof(unsigned short), "raw7a_t refreshed");

int tu2_f7a(void)
{
	return f7a();
}

int tu2_f7b(void)
{
	return f7b();
}

/*
 * check-name: preamble-fixed-enum-tu-attr
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-fixed-enum-tu-attr.inc ./preamble-fixed-enum-tu-attr-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\.32 *\$16
 *
 * check-error-start
preamble-fixed-enum-tu-attr.c: note: in included file (through builtin):
./preamble-fixed-enum-tu-attr.inc:15:23: warning: cast to restricted E7b
./preamble-fixed-enum-tu-attr.inc:17:17: warning: cast from restricted E7b
 * check-error-end
 */
