/*
 * Evaluating a preamble inline helper containing __builtin_has_attribute()
 * with a typeof() address-space error in TU1 must not drop that error in TU2.
 */
int tu2_as(int y)
{
	return f_ha_typeof_as(y);
}

/*
 * check-name: inline-copy-has-attr-as
 * check-command: sparse -std=gnu23 -Wno-decl -include ./inline-copy-has-attr.inc ./inline-copy-has-attr-as-tu1.inc $file
 *
 * check-error-start
./inline-copy-has-attr-as-tu1.inc: note: in included file (through builtin):
./inline-copy-has-attr.inc:37:49: error: incompatible types in conditional expression (different address spaces):
./inline-copy-has-attr.inc:37:49:    int <asn:1> *
./inline-copy-has-attr.inc:37:49:    int *
inline-copy-has-attr-as.c: note: in included file (through builtin):
./inline-copy-has-attr.inc:37:49: error: incompatible types in conditional expression (different address spaces):
./inline-copy-has-attr.inc:37:49:    int <asn:1> *
./inline-copy-has-attr.inc:37:49:    int *
 * check-error-end
 */
