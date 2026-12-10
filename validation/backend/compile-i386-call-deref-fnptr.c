/*
 * Verify that compile-i386 calls through an explicitly dereferenced
 * function pointer expression instead of loading the first word of the
 * callee's code and calling that. Only (**fpp)(x) needs a single load (of
 * *fpp).
 */

typedef int (*fn_t)(int);

extern fn_t get_fn(void);
extern int f(int);

int call_deref(fn_t fp, int x)
{
	return (*fp)(x);
}

int call_plain(fn_t fp, int x)
{
	return fp(x);
}

int call_deref2(fn_t *fpp, int x)
{
	return (**fpp)(x);
}

int call_ret_deref(int x)
{
	return (*get_fn())(x);
}

int call_cast_deref(unsigned long addr, int x)
{
	return (*(fn_t)addr)(x);
}

int call_direct(int x)
{
	return f(x) + (*f)(x) + (**f)(x);
}

/*
 * check-name: compile-i386-call-deref-fnptr
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): movl[[:space:]]*(%eax), %ecx
 * check-output-pattern(5): call[[:space:]]*\\*%eax
 * check-output-pattern(3): call[[:space:]]*f$
 */
