/*
 * Block-scope extern redeclarations with typeof() of the same object must
 * preserve the address space, noderef and safe attributes across blocks,
 * nested blocks, and later file-scope declarations, while still reporting
 * genuine mismatches.
 */
#define __percpu __attribute__((noderef, address_space(__percpu)))
#define __noderef __attribute__((noderef))
#define __safe __attribute__((safe))

void use_pcpu(int __percpu *p);

void same_block_1(void)
{
	extern int __percpu blk_pcpu;
	extern typeof(blk_pcpu) blk_pcpu;

	use_pcpu(&blk_pcpu);
}

void same_block_2(void)
{
	extern int __percpu blk_pcpu;

	use_pcpu(&blk_pcpu);
}

int __percpu blk_pcpu;

void unused_block(void)
{
	extern int __percpu unused_pcpu;
	extern typeof(unused_pcpu) unused_pcpu;
}

int __percpu unused_pcpu;

void nested_block(void)
{
	extern int __percpu nested_pcpu;
	{
		extern typeof(nested_pcpu) nested_pcpu;

		use_pcpu(&nested_pcpu);
	}
}

extern int __percpu file_nested_pcpu;

void nested_block_after_file(void)
{
	extern typeof(file_nested_pcpu) file_nested_pcpu;
	{
		extern typeof(file_nested_pcpu) file_nested_pcpu;

		use_pcpu(&file_nested_pcpu);
	}
}

extern int __percpu shadowed_pcpu;

void nested_block_shadowed(void)
{
	int shadowed_pcpu = 0;

	(void)shadowed_pcpu;
	{
		extern typeof(shadowed_pcpu) shadowed_pcpu;

		use_pcpu(&shadowed_pcpu);
	}
}

void attrs_1(void)
{
	extern int __noderef blk_nd;
	extern typeof(blk_nd) blk_nd;
	extern int * __safe blk_safe;
	extern typeof(blk_safe) blk_safe;

	(void)&blk_nd;
	(void)&blk_safe;
}

void attrs_2(void)
{
	extern int __noderef blk_nd;
	extern int * __safe blk_safe;

	(void)&blk_nd;
	(void)&blk_safe;
}

/* A genuine mismatch after a typeof() self-redeclaration must be reported. */
void mismatch_1(void)
{
	extern int __percpu bad_pcpu;
	extern typeof(bad_pcpu) bad_pcpu;

	use_pcpu(&bad_pcpu);
}

void mismatch_2(void)
{
	extern int bad_pcpu;

	(void)&bad_pcpu;
}

/*
 * check-name: redecl-address-space-block
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
redecl-address-space-block.c:70:27: warning: incorrect type in argument 1 (different address spaces)
redecl-address-space-block.c:70:27:    expected int [noderef] __percpu *p
redecl-address-space-block.c:70:27:    got int *
redecl-address-space-block.c:68:46: error: symbol 'shadowed_pcpu' redeclared with different type (different address spaces):
redecl-address-space-block.c:68:46:    int extern [addressable] shadowed_pcpu
redecl-address-space-block.c:60:21: note: previously declared as:
redecl-address-space-block.c:60:21:    int extern [addressable] [noderef] [toplevel] __percpu shadowed_pcpu
redecl-address-space-block.c:105:20: error: symbol 'bad_pcpu' redeclared with different type (different address spaces):
redecl-address-space-block.c:105:20:    int extern [addressable] bad_pcpu
redecl-address-space-block.c:98:33: note: previously declared as:
redecl-address-space-block.c:98:33:    int extern [addressable] [noderef] __percpu bad_pcpu
 * check-error-end
 */
