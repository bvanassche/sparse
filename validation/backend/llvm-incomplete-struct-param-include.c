/*
 * A struct declared in an -include preamble and used there as a function
 * parameter type must get the body of its definition in the main
 * translation unit, and an empty body if it is never defined, so that the
 * function declaration has a first-class parameter type.
 */
struct Q { int a; long b; };

int use(void)
{
	return get_p() != (void *)0 && get_q() != (void *)0;
}

/*
 * check-name: llvm-incomplete-struct-param-include
 * check-command: sparse-llvm-dis -m64 -Wno-decl -include backend/llvm-incomplete-struct-param-include.inc $file
 *
 * check-output-ignore
 * check-output-contains: %struct\\.P = type {}
 * check-output-contains: %struct\\.Q = type { i32, i64 }
 * check-output-contains: declare i32 @take_p(%struct\\.P)
 * check-output-contains: declare i32 @take_q(%struct\\.Q)
 */
