/*
 * Re-examining a preamble struct containing a nested flexible array member
 * after a C23 fixed-type enum gains __attribute__((aligned(N))) must not
 * emit duplicate -Wflexible-array-nested warnings. Keep this translation
 * unit error-free so has_error never masks warnings during re-examination.
 */
enum ef : unsigned char {
	EF_A = 1,
} __attribute__((aligned(16)));

_Static_assert(_Alignof(struct outer_flex) == 16, "outer_flex align");
_Static_assert(_Alignof(gof) == 16, "gof align");

/* Prove warnings remain active after re-examination (has_error == 0). */
struct outer_flex_probe {
	struct box_flex f;
};

int use_gof(void)
{
	return _Alignof(struct outer_flex_probe) + gof.f.v;
}

/*
 * check-name: extern-redecl-include-c23-flex
 * check-command: sparse -m64 -std=gnu23 -Wno-decl -Wflexible-array-nested -include ./extern-redecl-include-c23-flex.inc $file
 *
 * check-error-start
command-line: note: in included file (through builtin):
./extern-redecl-include-c23-flex.inc:8:25: warning: nested flexible array
extern-redecl-include-c23-flex.c:16:25: warning: nested flexible array
 * check-error-end
 */
