/*
 * A preamble static struct global containing an incomplete enum that remains
 * incomplete in TU1 must still receive updated alignment when TU2 completes
 * the shared named LLVM struct type.
 */
enum E { E_BIG = 1LL << 40 };

void *fb(void)
{
	return get_sg();
}

void write_b(void)
{
	s_g.x = E_BIG;
}

/*
 * check-name: llvm-preamble-enum-static-struct-tu
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl -include backend/llvm-preamble-enum-static-struct-tu.inc backend/llvm-preamble-enum-static-struct-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: %struct\.S = type { i64 }
 * check-output-contains: @s_g = private global %struct\.S zeroinitializer, align 8
 * check-output-contains: @s_g\.1 = private global %struct\.S zeroinitializer, align 8
 * check-output-excludes: align 1
 */
