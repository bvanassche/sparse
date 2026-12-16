/*
 * Anonymous typedef_source wrappers on redeclared preamble function typedefs
 * must not drop noreturn in apply_fn_ptr_modifiers()/parse_typename_td() or
 * break function definitions using the typedef in external_declaration().
 */
extern fn_t *fp __attribute__((noreturn));
extern typeof(fn_t __attribute__((noreturn))) *fp2;
extern fn_t f_td __attribute__((noreturn));

fn_t f_def
{
	(void)x;
}

int call_fp(void)
{
	fp(1);
}

int call_fp2(void)
{
	fp2(1);
}

int call_ftd(void)
{
	f_td(1);
}

/*
 * check-name: preamble-typedef-fn-attr-and-def
 * check-command: sparse -std=gnu17 -Wreturn-type -Wno-decl -include preamble-typedef-fn-attr-and-def.inc $file
 */
