/*
 * Decayed array parameters examined during parsing (e.g. via enum { E = sizeof(a) })
 * must still re-examine their saved outer SYM_ARRAY dimension when a referenced
 * C23 forward-declared enum completes, and inline functions with VLA parameters
 * must not emit duplicate -Wvla warnings per call site.
 */
enum e_p : unsigned char;
struct box_p {
	char pad;
	enum e_p e;
};

void f_p(int a[1 / (sizeof(struct box_p) == 2)])
{
	enum { E = sizeof(a) };
	_Static_assert(E == sizeof(int *), "decayed param sizeof");
	(void)E;
}

enum e_p : unsigned char { EP = 1 } __attribute__((aligned(16)));

static inline int f_param(int n, int a[n])
{
	return a[0];
}

int call_param(int k, int *p)
{
	return f_param(k, p) + f_param(k + 1, p);
}

enum e_fwd : unsigned char;
struct box_fwd {
	char pad;
	enum e_fwd e;
};
extern struct box_fwd gb_fwd;
extern int gn_fwd;

static inline int f_param_fwd(int a[(gb_fwd, gn_fwd)])
{
	return a[0];
}

enum e_fwd : unsigned char { EFWD = 1 } __attribute__((aligned(16)));

int call_param_fwd(int *p)
{
	return f_param_fwd(p) + f_param_fwd(p);
}

/*
 * check-name: reexam-vla-param-reexam
 * check-command: sparse -std=gnu23 -Wno-decl -Wvla $file
 *
 * check-error-start
reexam-vla-param-reexam.c:13:18: warning: division by zero
reexam-vla-param-reexam.c:13:18: warning: Variable length array is used.
reexam-vla-param-reexam.c:22:40: warning: Variable length array is used.
reexam-vla-param-reexam.c:40:44: warning: Variable length array is used.
 * check-error-end
 */
