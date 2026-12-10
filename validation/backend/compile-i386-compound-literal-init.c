/*
 * Compound literals outside a function body and C23 compound literals with
 * the static storage class have static storage duration. Emit them under a
 * local label when a static initializer takes their address instead of
 * emitting zeroes or no object at all. Warn about the compound literals
 * that cannot be emitted yet.
 */
struct s {
	int a, b;
};

int *g_cl[] = { (int[]){ 201, 202 }, &(int){ 203 } };
int *g_cl_sc = &(int){ 204 };
int *g_off = (int[]){ 205, 206, 207 } + 2;
struct s *g_st = &(struct s){ 208, 209 };
int **g_pp = &(int *){ &(int){ 210 } };
const char *g_str = (char[]){ "abc" };
double *g_dbl = &(double){ 2.5 };

int f(void)
{
	static int *q = &(static int){ 211 };

	return (*q)++;
}

/*
 * check-name: compile-i386-compound-literal-init
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: ^[[:space:]]*\\.zero
 * check-output-contains: ^g_cl_sc:$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*201$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*202$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*203$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*204$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*205$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*206$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*207$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*208$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*209$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*210$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*211$
 * check-output-pattern(1): ^[[:space:]]*\\.string[[:space:]]*"abc"$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*\\.L[0-9]*[+]8$
 * check-output-pattern(8): ^[[:space:]]*\\.long[[:space:]]*\\.L[0-9]*$
 * check-output-pattern(11): ^\\.L[0-9]*:$
 * check-output-excludes: movl[[:space:]]*\\$211
 *
 * check-error-start
backend/compile-i386-compound-literal-init.c:18:19: warning: compound literal initializer not implemented
 * check-error-end
 */
