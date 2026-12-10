/*
 * copy_expression() must duplicate expr->has_attr_sym via copy_type() for
 * type-name __builtin_has_attribute() operands so evaluating a preamble
 * inline helper in TU1 does not mutate fn->inline_stmt for TU2 or examine
 * template local variables twice.
 */
enum ef : unsigned char {
	EF_A = 1,
} __attribute__((aligned(16)));

int tu2(int y)
{
	int has_packed = f_ha_choose();

	return (100 / has_packed) + f_ha_vla(y) + f_ha_typeof_as(y);
}

/*
 * check-name: inline-copy-has-attr
 * check-command: sparse -std=gnu23 -Wno-decl -Wvla -include ./inline-copy-has-attr.inc ./inline-copy-has-attr-tu1.inc $file
 *
 * check-error-start
./inline-copy-has-attr-tu1.inc: note: in included file (through builtin):
./inline-copy-has-attr.inc:19:44: warning: Variable length array is used.
./inline-copy-has-attr.inc:42:15: warning: Variable length array is used.
inline-copy-has-attr.c: note: in included file (through builtin):
./inline-copy-has-attr.inc:19:44: warning: Variable length array is used.
./inline-copy-has-attr.inc:37:49: error: incompatible types in conditional expression (different address spaces):
./inline-copy-has-attr.inc:37:49:    int <asn:1> *
./inline-copy-has-attr.inc:37:49:    int *
 * check-error-end
 */
