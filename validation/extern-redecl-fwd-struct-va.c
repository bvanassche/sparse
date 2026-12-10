/*
 * Forward-declared struct/union tags completed later with a
 * context-dependent expression (such as __builtin_va_start) must not be
 * examined during run_deferred_duplicate_checks() with current_fn == NULL,
 * while genuine conflicts on ordinary forward-declared structs must still be
 * reported.
 */
static inline int f_inline_td(int n, ...)
{
	__builtin_va_list ap;
	struct S;
	typedef struct S S_t;
	struct S {
		typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; })) a;
	};
	extern S_t w;
	extern S_t w;

	return w.a;
}

int use_inline_td(void);
int use_inline_td(void)
{
	return f_inline_td(1, 2);
}

int f_direct(int n, ...);
int f_direct(int n, ...)
{
	__builtin_va_list ap;
	struct S;
	struct Outer {
		struct S *p;
	};
	extern struct S w;
	extern struct S w;
	extern struct S *p;
	extern struct S *p;
	extern struct Outer o;
	extern struct Outer o;
	struct S {
		typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; })) a;
	};

	(void)&w;
	(void)p;
	(void)&o;
	return 0;
}

static inline int f_sizeof_array(int n, ...)
{
	__builtin_va_list ap;
	struct S;
	struct S *p = (void *)0;
	struct S {
		typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; })) a;
	};
	extern char arr[sizeof(*p)];
	extern char arr[sizeof(*p)];

	(void)p;
	return arr[0];
}

static inline int f_typeof_expr(int n, ...)
{
	__builtin_va_list ap;
	struct S;
	struct S *p = (void *)0;
	struct S {
		typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; })) a;
	};
	extern typeof(p->a) x;
	extern typeof(p->a) x;
	extern typeof(*p) w;
	extern typeof(*p) w;
	extern typeof_unqual(*p) wu;
	extern typeof_unqual(*p) wu;
	extern typeof(({ sizeof(*p); })) st;
	extern typeof(({ sizeof(*p); })) st;

	(void)p;
	return x + w.a + wu.a + (int)st;
}

static inline int f_autotype_tag(int n, ...)
{
	__builtin_va_list ap;
	struct S;
	struct S *p = (void *)0;
	struct S {
		typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; })) a;
	};
	__auto_type local = p->a;
	extern typeof(local) y;
	extern typeof(local) y;

	(void)p;
	return y;
}

int use_expr_tags(void);
int use_expr_tags(void)
{
	return f_sizeof_array(1, 2) + f_typeof_expr(1, 2) + f_autotype_tag(1, 2);
}

void f_genuine_conflict(void);
void f_genuine_conflict(void)
{
	struct Good;
	extern struct Good g;
	extern int g;
	struct Good {
		int a;
	};

	(void)&g;
}

/*
 * check-name: extern-redecl-fwd-struct-va
 *
 * check-error-start
extern-redecl-fwd-struct-va.c:115:20: error: symbol 'g' redeclared with different type (different base types):
extern-redecl-fwd-struct-va.c:115:20:    int extern [addressable] g
extern-redecl-fwd-struct-va.c:114:28: note: previously declared as:
extern-redecl-fwd-struct-va.c:114:28:    struct Good extern g
 * check-error-end
 */
