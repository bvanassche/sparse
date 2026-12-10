/*
 * Nested typeof() must not hide the type named by the inner typeof() from
 * the checks for void declarations, '(void)' parameter lists and the
 * signedness of enum bitfields.
 */
enum E { A = -1 } e;
struct S {
	typeof(typeof(e)) b : 3;
};

extern void v;
void fv(typeof(typeof(v)));

void use_fv(void)
{
	fv();
}

typeof(typeof(v)) vx2;

/*
 * check-name: typeof-nested-base-type
 * check-command: sparse -Wno-decl -Wdefault-bitfield-sign $file
 *
 * check-error-start
typeof-nested-base-type.c:19:22: error: void declaration
 * check-error-end
 */
