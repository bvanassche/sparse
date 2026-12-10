/*
 * Static globals declared or initialized in an -include preamble must be
 * isolated per translation unit so TU2 emits its own private LLVM global
 * instead of overwriting TU1's initializer or aliasing TU1's storage.
 */
static int s = 222;
int f2(void)
{
	return s + s_init;
}
int (*g2)(void) = &get_s;

/*
 * check-name: llvm-multi-tu-preamble-static-global
 * check-command: sparse-llvm-dis -std=c11 -Wno-decl -include backend/llvm-multi-tu-preamble-static-global.inc backend/llvm-multi-tu-preamble-static-global-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: @s = private global i32 111,
 * check-output-contains: @s\\.[0-9][0-9]* = private global i32 222,
 * check-output-contains: @s_init = private global i32 10,
 * check-output-contains: @s_init\\.[0-9][0-9]* = private global i32 10,
 * check-output-contains: define internal i32 @get_s()
 * check-output-contains: define internal i32 @get_s\\.[0-9][0-9]*()
 */
