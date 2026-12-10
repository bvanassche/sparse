/*
 * Deferred-typeof K&R parameters of an enumeration type narrower than 'int'
 * must use the promoted i32 ABI type in sparse-llvm for both definitions
 * and calls.
 */
enum __attribute__((packed)) pe { PE0 = 0, PE1 = 1 };
enum pe ev;

int g_pe(int x);

int call_before(void)
{
	return g_pe(PE1);
}

int g_pe(x)
	typeof(ev) x;
{
	return x;
}

int call_after(void)
{
	return g_pe(PE1);
}

/*
 * check-name: llvm-kr-typeof-enum-promote
 * check-command: sparse-llvm-dis -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 *
 * check-output-ignore
 * check-output-contains: define i32 @g_pe(i32
 * check-output-contains: call i32 @g_pe(i32 1)
 * check-output-excludes: @g_pe(i8
 */
