/*
 * Taking the address of an inline-only function must not emit an external
 * assembly definition in compile-i386, while promoted inline definitions
 * must still be emitted.
 */

extern int u(int);
extern inline __attribute__((gnu_inline)) int u(int x)
{
	return x + 11;
}

int (*get_u(void))(int)
{
	return u;
}

inline int f(int x)
{
	return x + 22;
}

int (*get_f(void))(int)
{
	extern int f(int);
	return f;
}

extern int p(int);
inline int p(int x)
{
	return x + 44;
}

int (*get_p(void))(int)
{
	return p;
}

extern inline __attribute__((gnu_inline)) int gp(int x)
{
	return x + 55;
}
inline __attribute__((gnu_inline)) int gp(int);

int (*get_gp(void))(int)
{
	return gp;
}

/*
 * check-name: compile-i386-inline-only-extern-addr
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^\\.globl get_u$
 * check-output-contains: ^\\.globl get_f$
 * check-output-contains: ^\\.globl p$
 * check-output-contains: ^\\.globl gp$
 * check-output-excludes: ^\\.globl u$
 * check-output-excludes: ^\\.globl f$
 * check-output-excludes: ^u:$
 * check-output-excludes: ^f:$
 */
