extern inline __attribute__((gnu_inline)) int ok_gnu_inline(int x)
{
	return x;
}

extern inline int bad_extern_inline(int x)
{
	return x;
}

inline __attribute__((gnu_inline)) int bad_no_extern(int x)
{
	return x;
}

int __attribute__((gnu_inline)) bad_no_inline(int x)
{
	return x;
}

extern inline int ok_post_attr(int x) __attribute__((gnu_inline))
{
	return x;
}

extern __attribute__((gnu_inline)) int bad_extern_no_inline(int x)
{
	return x;
}

int plain_nonstatic(int x)
{
	return x;
}

static int (*fp_ok)(int) = ok_gnu_inline;
static int (*fp_ok2)(int) = ok_post_attr;
static int (*fp_ei)(int) = bad_extern_inline;
static int (*fp_ne)(int) = bad_no_extern;

/*
 * check-name: gnu-inline-wdecl
 *
 * check-error-start
gnu-inline-wdecl.c:26:40: warning: function 'bad_extern_no_inline' with external linkage has definition
gnu-inline-wdecl.c:16:33: warning: symbol 'bad_no_inline' was not declared. Should it be static?
gnu-inline-wdecl.c:26:40: warning: symbol 'bad_extern_no_inline' was not declared. Should it be static?
gnu-inline-wdecl.c:31:5: warning: symbol 'plain_nonstatic' was not declared. Should it be static?
gnu-inline-wdecl.c:6:19: warning: symbol 'bad_extern_inline' was not declared. Should it be static?
gnu-inline-wdecl.c:11:40: warning: symbol 'bad_no_extern' was not declared. Should it be static?
 * check-error-end
 */
