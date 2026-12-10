/*
 * Taking the address of an inline-only function (extern inline gnu_inline or
 * C99 inline without a file-scope external-definition trigger) must not emit
 * an external definition in sparse-llvm, so a later TU's external definition
 * is emitted instead and unprovided symbols remain declarations. Promoted C99
 * inline and gnu_inline definitions must still be emitted.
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

inline int d(int x)
{
	return x + 33;
}

int (*get_d(void))(int)
{
	return d;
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
 * check-name: llvm-inline-only-extern-addr
 * check-command: sparse-llvm-dis -Wno-decl $file ./backend/llvm-inline-only-extern-addr-tu2.inc
 *
 * check-output-ignore
 * check-output-contains: define i32 @u(i32
 * check-output-contains: add i32 .*, 101$
 * check-output-excludes: add i32 .*, 11$
 * check-output-contains: define i32 @f(i32
 * check-output-contains: add i32 .*, 202$
 * check-output-excludes: add i32 .*, 22$
 * check-output-contains: declare i32 @d(i32)$
 * check-output-excludes: define .* @d(
 * check-output-contains: define i32 @p(i32
 * check-output-contains: add i32 .*, 44$
 * check-output-contains: define i32 @gp(i32
 * check-output-contains: add i32 .*, 55$
 */
