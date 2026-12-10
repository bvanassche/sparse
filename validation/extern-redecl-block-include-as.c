/*
 * Block-scope extern declarations in a -include preamble (both before and
 * after a preamble inline definition) must not trigger premature body
 * evaluation before the main translation unit completes forward-declared tags.
 */
struct sf {
	int x;
} __as1;

void caller(void)
{
	blk_as();
	blk_as_after();
}

void (*take_ool(void))(void)
{
	return blk_as;
}

/*
 * check-name: extern-redecl-block-include-as
 * check-command: sparse -std=gnu11 -Wno-decl -include ./extern-redecl-block-include-as.inc $file
 *
 * check-error-start
extern-redecl-block-include-as.c: note: in included file (through builtin):
./extern-redecl-block-include-as.inc:21:12: warning: incorrect type in assignment (different address spaces)
./extern-redecl-block-include-as.inc:21:12:    expected void *extern [addressable] [toplevel] vp
./extern-redecl-block-include-as.inc:21:12:    got struct sf <asn:1> *
./extern-redecl-block-include-as.inc:21:12: warning: incorrect type in assignment (different address spaces)
./extern-redecl-block-include-as.inc:21:12:    expected void *extern [addressable] [toplevel] vp
./extern-redecl-block-include-as.inc:21:12:    got struct sf <asn:1> *
./extern-redecl-block-include-as.inc:26:12: warning: incorrect type in assignment (different address spaces)
./extern-redecl-block-include-as.inc:26:12:    expected void *extern [addressable] [toplevel] vp
./extern-redecl-block-include-as.inc:26:12:    got struct sf <asn:1> *
 * check-error-end
 */
