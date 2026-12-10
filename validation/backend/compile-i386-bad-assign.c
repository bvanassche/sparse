/*
 * Invalid assignment and increment/decrement targets must not cause
 * misaligned union access or NULL dereferences in x86_address_gen(),
 * x86_assignment(), or emit_inc_dec().
 */
void bad_assign(void)
{
	int x = 0;

	1 = 2;
	1++;
	++1;
	x = ;
	(void)x;
}

struct bad_cast_s { int a; };

void bad_cast_init(void)
{
	struct bad_cast_s ls = (int);
	(void)ls;
}

/*
 * check-name: compile-i386-bad-assign
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-error-start
backend/compile-i386-bad-assign.c:13:11: error: expression expected before ';'
backend/compile-i386-bad-assign.c:10:11: error: not an lvalue
backend/compile-i386-bad-assign.c:11:10: error: need lvalue expression for ++/--
backend/compile-i386-bad-assign.c:12:9: error: need lvalue expression for ++/--
backend/compile-i386-bad-assign.c:21:33: error: invalid initializer
 * check-error-end
 */
