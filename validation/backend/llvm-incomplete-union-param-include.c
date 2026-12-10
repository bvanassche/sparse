/*
 * A union forward-declared in an -include preamble and used there in a
 * function parameter or return type must remain an opaque named LLVM struct
 * completed in place when defined in the main translation unit so calls and
 * function declarations agree on the completed union type.
 */

union U {
	int a;
	long b;
};

union U ret_u(void)
{
	union U u = { 0 };

	return u;
}

int call_direct(void)
{
	union U u = { 0 };

	return take_u(u);
}

int call_ret_fp(void)
{
	union U u = pre_get_ret()();

	return u.a;
}

int use_never(void)
{
	return pre_get_never() != (void *)0;
}

/*
 * check-name: llvm-incomplete-union-param-include
 * check-command: sparse-llvm-dis -m64 -Wno-decl -include backend/llvm-incomplete-union-param-include.inc $file
 *
 * check-output-ignore
 * check-output-contains: %union\\.U = type { \\[8 x i8\\] }
 * check-output-contains: %union\\.NeverU = type {}
 * check-output-contains: declare i32 @take_u(%union\\.U)
 * check-output-contains: call i32 @take_u(%union\\.U zeroinitializer)
 * check-output-contains: define %union\\.U @ret_u()
 * check-output-contains: declare i32 @take_never_u(%union\\.NeverU)
 */
