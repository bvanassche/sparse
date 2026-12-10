/*
 * Verify forward-declared structs and unions referenced in an -include
 * preamble remain incomplete until defined in the main translation unit, so
 * subsequent definitions and constant initializers use the complete LLVM
 * struct body and non-zero union size.
 */

struct fwd_s {
	int a;
	int b;
};

struct fwd_s g_fwd = { 10, 20 };
struct fwd_s g_fwd_zero;

struct fwd_node {
	struct fwd_node *next;
	int val;
};

struct fwd_node g_node = { &g_node, 7 };

union fwd_u {
	int a;
	long b;
};

union fwd_u g_u;

int read_a(void)
{
	return g_fwd.a;
}

/*
 * check-name: llvm-fwd-struct-include
 * check-command: sparse-llvm-dis -m64 -Wno-decl -include backend/llvm-fwd-struct-include.inc $file
 *
 * check-output-ignore
 * check-output-contains: %struct\\.fwd_s = type { i32, i32 }
 * check-output-contains: @g_fwd = global %struct\\.fwd_s { i32 10, i32 20 }
 * check-output-contains: %struct\\.fwd_node = type { \\(%struct\\.fwd_node\\*\\|ptr\\), i32 }
 * check-output-contains: @g_node = global %struct\\.fwd_node { \\(%struct\\.fwd_node\\*\\|ptr\\) @g_node, i32 7 }
 * check-output-contains: %struct\\.still_opaque = type opaque
 * check-output-contains: %union\\.fwd_u = type { \\[8 x i8\\] }
 * check-output-contains: @g_u = global %union\\.fwd_u zeroinitializer, align 8
 */
