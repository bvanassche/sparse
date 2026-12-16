/*
 * declaration_specifiers() must not eagerly evaluate a preamble typedef
 * containing nested deferred typeof() inside an unprototyped function type
 * before later TU declarations/attributes are parsed, while still inheriting
 * the composite callback prototype at evaluation time.
 */
outer_fn_t g_fn;

enum __attribute__((aligned(16))) G : unsigned char;

_Static_assert(sizeof((*g_fn)((void (*)(int))0)) == 8, "TU1 8-byte return");

void bad_call(void)
{
	(*g_fn)((void (*)(double))0);
}

/*
 * check-name: preamble-typedef-unproto-nested-typeof
 * check-command: sparse -std=gnu17 -Wno-decl -include preamble-typedef-unproto-nested-typeof.inc $file
 *
 * check-error-start
preamble-typedef-unproto-nested-typeof.c:15:18: warning: incorrect type in argument 1 (incompatible argument 1 (different base types))
preamble-typedef-unproto-nested-typeof.c:15:18:    expected void ( *cb )( ... )
preamble-typedef-unproto-nested-typeof.c:15:18:    got void ( * )( ... )
 * check-error-end
 */
