/*
 * __func__, __FUNCTION__ and __PRETTY_FUNCTION__ are lazily bound static
 * char arrays that do not appear in any declaration list. Function-local
 * static pointers initialized from them must live in .data with a .long
 * relocation to a single .rodata copy of the function name instead of
 * being reinitialized on every call.
 */
const char *fn_scalar(int set)
{
	static const char *p = __func__;

	if (set)
		p = "changed";
	return p;
}

const char *fn_function(void)
{
	static const char *q = __FUNCTION__;

	return q;
}

const char *fn_pretty(void)
{
	static const char *r = __PRETTY_FUNCTION__ + 3;

	return r;
}

int fn_twice(void)
{
	static const char *a = __func__;
	static const char *b = __func__ + 1;

	return b - a;
}

/*
 * check-name: compile-i386-func-name
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): \\.string[[:space:]]*"fn_scalar"
 * check-output-pattern(1): \\.string[[:space:]]*"fn_function"
 * check-output-pattern(1): \\.string[[:space:]]*"fn_pretty"
 * check-output-pattern(1): \\.string[[:space:]]*"fn_twice"
 * check-output-pattern(3): \\.long[[:space:]]*\\.L[0-9][0-9]*$
 * check-output-pattern(1): \\.long[[:space:]]*\\.L[0-9][0-9]*+3$
 * check-output-pattern(1): \\.long[[:space:]]*\\.L[0-9][0-9]*+1$
 * check-output-excludes: movl[[:space:]]*\\$\\.L[0-9][0-9]*, \\$
 */
