/*
 * Block-scope extern redeclarations inside preamble inline functions must
 * preserve genuine type mismatches against TU0 preamble object definitions.
 */
enum __attribute__((aligned(16))) G : unsigned char;

int tu1_bad1(void)
{
	return bad_double_blk(0);
}

int tu1_bad2(void)
{
	return bad_dep_double_blk(0);
}

/*
 * check-name: preamble-block-extern-tu0-mismatch
 * check-command: sparse -std=gnu23 -Wno-decl -include preamble-block-extern-tu0-mismatch.inc preamble-block-extern-tu0-mismatch-tu0.inc $file
 *
 * check-error-start
preamble-block-extern-tu0-mismatch.c: note: in included file (through builtin):
preamble-block-extern-tu0-mismatch.inc:10:51: error: symbol 'g_obj' redeclared with different type (different base types):
preamble-block-extern-tu0-mismatch.inc:10:51:    double extern g_obj
preamble-block-extern-tu0-mismatch.inc:6:5: note: previously declared as:
preamble-block-extern-tu0-mismatch.inc:6:5:    short [addressable] [toplevel] [usertype] g_obj
preamble-block-extern-tu0-mismatch.inc:18:76: error: symbol 'g_obj' redeclared with different type (different base types):
preamble-block-extern-tu0-mismatch.inc:18:76:    double extern g_obj
preamble-block-extern-tu0-mismatch.inc:6:5: note: previously declared as:
preamble-block-extern-tu0-mismatch.inc:6:5:    short [addressable] [toplevel] [usertype] g_obj
 * check-error-end
 */
