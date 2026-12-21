/*
 * Upgrading an unsized preamble array of an incomplete enum to a sized array
 * after enum completion must not be reverted to [0 x T] at end of module.
 */
enum E { E_BIG = 1LL << 40 };
enum E ea[2] = { 0, 0 };
static enum E sea[4];

void write_all(void)
{
	ea[1] = E_BIG;
	sea[3] = E_BIG;
}

/*
 * check-name: llvm-preamble-enum-sized-array
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl -include backend/llvm-preamble-enum-sized-array.inc $file
 *
 * check-output-ignore
 * check-output-contains: @ea = global \\[2 x i64\\] zeroinitializer, align 8
 * check-output-contains: @sea = private global \\[4 x i64\\] zeroinitializer, align 8
 * check-output-excludes: \\[0 x i64\\]
 */
