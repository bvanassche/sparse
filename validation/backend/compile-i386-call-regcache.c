/*
 * Verify compile-i386 invalidates cached register values across function calls
 * so caller-saved registers (%eax, %ecx, %edx) and modified globals are
 * reloaded after a call, including indirect sret calls that load the callee
 * pointer into %eax after the pre-push flush.
 */

struct big {
	int a, b, c;
};

extern int clobber(int x);
extern int g_val;
extern struct big (*g_sret_fn)(int);

int keep_local_after_call(int a)
{
	int b = a + 5;
	clobber(b);
	return b;
}

int global_after_call(void)
{
	int x = g_val;
	clobber(x);
	return g_val;
}

void *sret_indirect_after_call(void)
{
	g_sret_fn(1);
	return (void *)g_sret_fn;
}

/*
 * check-name: compile-i386-call-regcache
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: already have register
 * check-output-contains: movl[[:space:]]*(%esp), %eax
 * check-output-contains: movl[[:space:]]*g_val, %eax.*# return
 * check-output-pattern(2): movl[[:space:]]*g_sret_fn, %eax
 */
