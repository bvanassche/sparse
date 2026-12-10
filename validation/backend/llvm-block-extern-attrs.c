/*
 * External globals referenced or upgraded from block-scope extern
 * declarations must receive and propagate thread_local, constant, and
 * alignment attributes on the emitted LLVM global.
 */
extern int upg_g;
int tent_blk;

int use_blk(void)
{
	extern __thread int blk_tls;
	extern const int blk_c;
	extern int __attribute__((aligned(64))) blk_al;

	return blk_tls + blk_c + blk_al;
}

int f1_upg(void)
{
	return upg_g;
}

int f2_upg(void)
{
	extern int __attribute__((aligned(64))) upg_g;

	return upg_g;
}

int use_tent_blk(void)
{
	extern __attribute__((aligned(64))) int tent_blk;

	return tent_blk;
}

/*
 * check-name: llvm-block-extern-attrs
 * check-command: sparse-llvm-dis -m64 -std=c11 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @blk_tls = external thread_local global i32
 * check-output-contains: @blk_c = external constant i32
 * check-output-contains: @blk_al = external global i32, align 64
 * check-output-contains: @upg_g = external global i32, align 64
 * check-output-contains: @tent_blk = global i32 0, align 64
 */
