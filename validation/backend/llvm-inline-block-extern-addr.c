/*
 * Taking the address of a static inline function through a block-scope
 * extern declaration must emit the internal definition and bind the call
 * site to it rather than leaving an undefined declaration.
 */
static inline int get_inl(void)
{
	return 42;
}

int f2(void)
{
	extern int get_inl(void);
	int (*p)(void) = get_inl;

	return p();
}

/*
 * check-name: llvm-inline-block-extern-addr
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: call i32 @get_inl()
 * check-output-contains: define internal i32 @get_inl()
 * check-output-excludes: ^declare
 */
