/*
 * Inlining a -include preamble function in an earlier TU must not mutate
 * shared AST nodes inside fn->inline_stmt in place; a later TU that completes
 * forward-declared tags must evaluate a fresh copy against the completed types.
 */
enum ef : unsigned char {
	A = 1,
} __attribute__((aligned(16)));

struct sf {
	int x;
} __as1;

int tu2_c23(void)
{
	return check_sz(2) + check_type_sz(2) + check_al(1) +
	       check_off(1) + check_ptr(2);
}

void tu2_as_warn(void)
{
	assign_sv();
	assign_sfp();
}

int tu2_as_err(int c)
{
	(void)cond_sfp(c);
	return cmp_sfp();
}

/*
 * check-name: inline-copy-reexam
 * check-command: sparse -std=gnu23 -Wno-decl -include ./inline-copy-reexam.inc ./inline-copy-reexam-tu1.inc $file
 *
 * check-error-start
inline-copy-reexam.c: note: in included file (through builtin):
./inline-copy-reexam.inc:43:12: warning: incorrect type in assignment (different address spaces)
./inline-copy-reexam.inc:43:12:    expected void *extern [addressable] [assigned] [toplevel] vp
./inline-copy-reexam.inc:43:12:    got struct sf <asn:1> *
./inline-copy-reexam.inc:48:12: warning: incorrect type in assignment (different address spaces)
./inline-copy-reexam.inc:48:12:    expected void *extern [addressable] [assigned] [toplevel] vp
./inline-copy-reexam.inc:48:12:    got struct sf <asn:1> *extern [addressable] [toplevel] sfp
./inline-copy-reexam.inc:58:18: error: incompatible types in conditional expression (different address spaces):
./inline-copy-reexam.inc:58:18:    struct sf <asn:1> *
./inline-copy-reexam.inc:58:18:    void *
./inline-copy-reexam.inc:53:20: error: incompatible types in comparison expression (different base types):
./inline-copy-reexam.inc:53:20:    struct sf <asn:1> *
./inline-copy-reexam.inc:53:20:    void *
 * check-error-end
 */
