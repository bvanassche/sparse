/*
 * Neither a block-scope inline gnu_inline declaration nor a nested inline
 * gnu_inline function may promote to extern_def and trigger false cross-TU
 * "multiple definitions" warnings against external definitions in another TU.
 */
extern inline __attribute__((gnu_inline)) int gi(void)
{
	return 1;
}

static int caller(void)
{
	inline __attribute__((gnu_inline)) int gi(void);
	return gi();
}

static int outer_nested(void)
{
	inline __attribute__((gnu_inline)) int nest(void)
	{
		return 1;
	}
	return nest() + caller();
}

/*
 * check-name: gnu-inline-block-scope-multi-tu
 * check-command: sparse -Wno-decl gnu-inline-block-scope-multi-tu-tu1.inc $file
 */
