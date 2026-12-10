/*
 * Conflicting declarations must be reported even if none of these is a
 * definition.
 */
int f(int x);
long f(int x);

extern int e;
extern long e;

static inline int si(void);
static inline long si(void);

void blk(void);
void blk(void)
{
	extern int b;
	extern long b;
}

/* Compatible redeclarations must not be reported. */
int ok_proto(int x);
int ok_proto();
int ok_proto(int);

extern int ok_arr[];
extern int ok_arr[10];

int ok_attr(int x);
int __attribute__((pure)) ok_attr(int x);

extern const char *ok_ptr;
extern const char *ok_ptr;

/*
 * Parameter types that refer to an earlier parameter must not be reported
 * if these are compatible.
 */
void ok_vla(int n, char buf[n]);
void ok_vla(int n, char buf[n]);

void ok_typeof(int a, typeof(a) b);
void ok_typeof(int a, typeof(a) b);

/* Nor if only one of the declarations has such a parameter type. */
void ok_vla_chain(int n, char buf[n]);
void ok_vla_chain(int n, char *buf);

static inline int ok_typeof_def(int a, typeof(a) b)
{
	return a + b;
}
static inline int ok_typeof_def(int a, int b);

/* Nor if the name of that parameter is also the name of another symbol. */
struct shadowed { int x; } shadow;
void ok_shadow(int shadow, char buf[shadow]);
void ok_shadow(int shadow, char buf[shadow]);

void ok_shadow_typeof(int shadow, typeof(shadow) b);
void ok_shadow_typeof(int shadow, int b);

/* Conflicts between such declarations must be reported. */
void vla_conflict(int n, char buf[n]);
long vla_conflict(int n, char buf[n]);

void typeof_conflict(int a, typeof(a) b);
void typeof_conflict(int a, long b);

/*
 * A statement expression in the type of a block scope declaration can only
 * be evaluated in the context of the enclosing function.
 */
int blk_stmt_expr(int n);
int blk_stmt_expr(int n)
{
	typedef typeof(({ if (n) return 1; 0; })) td_t;
	struct st { typeof(({ if (n) return 1; 0; })) a; };
	extern typeof(({ if (n) return 1; 0; })) b_stmt_expr;
	extern typeof(({ if (n) return 1; 0; })) b_stmt_expr;
	extern td_t b_td;
	extern td_t b_td;
	extern struct st b_st;
	extern struct st b_st;
	extern typeof(({ if (n) return 1; 0; })) b_ctx_conflict;
	extern int b_ctx_conflict;
	extern long b_ctx_conflict;

	return 0;
}

static inline int blk_stmt_expr_inline(int n)
{
	typeof(({ if (n) return 1; 0; })) y;
	extern typeof(y) b_loc;
	extern typeof(y) b_loc;

	return b_loc;
}

/*
 * Neither an identifier in another declarator of the same declaration nor
 * an identifier in a context or ignored attribute prevents that a conflict
 * is reported.
 */
void sibling_vla(int n, char buf[n]), sibling(int);
long sibling(int);

void ctx_attr(int) __attribute__((context(lock, 0, 1)));
long ctx_attr(int) __attribute__((context(lock, 0, 1)));

__attribute__((format(printf, 1, 2))) int fmt_attr(const char *fmt, ...);
long fmt_attr(const char *fmt, ...);

/*
 * An __auto_type initializer determines the type of the declared symbol, so a
 * statement expression in that initializer makes the symbol context-dependent.
 */
static inline int blk_autotype_va_start_inline(int n, ...)
{
	__builtin_va_list ap;
	__auto_type local = ({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; });
	extern typeof(local) b_autotype;
	extern typeof(local) b_autotype;

	return b_autotype;
}

int call_blk_autotype_va_start_inline(void)
{
	return blk_autotype_va_start_inline(1, 2);
}

/*
 * Direct __builtin_va_start() calls without a statement expression also depend
 * on the enclosing variadic function context.
 */
static inline int blk_direct_va_start_inline(int n, ...)
{
	__builtin_va_list ap;
	__auto_type local = (__builtin_va_start(ap, n), 0);
	extern typeof((__builtin_va_start(ap, n), 0)) b_va_typeof;
	extern typeof((__builtin_va_start(ap, n), 0)) b_va_typeof;
	extern typeof(local) b_va_auto;
	extern typeof(local) b_va_auto;

	__builtin_va_end(ap);
	return b_va_typeof + b_va_auto;
}

int blk_direct_va_start_noninline(int n, ...)
{
	__builtin_va_list ap;
	extern typeof((__builtin_va_start(ap, n), 0)) b_va_noninl;
	extern typeof((__builtin_va_start(ap, n), 0)) b_va_noninl;

	return b_va_noninl;
}

/*
 * check-name: extern-redecl
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-vla $file
 *
 * check-error-start
extern-redecl.c:6:6: error: symbol 'f' redeclared with different type (different type sizes):
extern-redecl.c:6:6:    long extern [addressable] [signed] [toplevel] f( ... )
extern-redecl.c:5:5: note: previously declared as:
extern-redecl.c:5:5:    int extern [addressable] [signed] [toplevel] f( ... )
extern-redecl.c:9:13: error: symbol 'e' redeclared with different type (different type sizes):
extern-redecl.c:9:13:    long extern [addressable] [toplevel] e
extern-redecl.c:8:12: note: previously declared as:
extern-redecl.c:8:12:    int extern [addressable] [toplevel] e
extern-redecl.c:12:20: error: symbol 'si' redeclared with different type (different type sizes):
extern-redecl.c:12:20:    long static inline [signed] [toplevel] si( ... )
extern-redecl.c:11:19: note: previously declared as:
extern-redecl.c:11:19:    int static inline [signed] [toplevel] si( ... )
extern-redecl.c:18:21: error: symbol 'b' redeclared with different type (different type sizes):
extern-redecl.c:18:21:    long extern b
extern-redecl.c:17:20: note: previously declared as:
extern-redecl.c:17:20:    int extern b
extern-redecl.c:65:6: error: symbol 'vla_conflict' redeclared with different type (different base types):
extern-redecl.c:65:6:    long extern [addressable] [signed] [toplevel] vla_conflict( ... )
extern-redecl.c:64:6: note: previously declared as:
extern-redecl.c:64:6:    void extern [addressable] [toplevel] vla_conflict( ... )
extern-redecl.c:68:6: error: symbol 'typeof_conflict' redeclared with different type (incompatible argument 2 (different type sizes)):
extern-redecl.c:68:6:    void extern [addressable] [toplevel] typeof_conflict( ... )
extern-redecl.c:67:6: note: previously declared as:
extern-redecl.c:67:6:    void extern [addressable] [toplevel] typeof_conflict( ... )
extern-redecl.c:87:21: error: symbol 'b_ctx_conflict' redeclared with different type (different type sizes):
extern-redecl.c:87:21:    long extern b_ctx_conflict
extern-redecl.c:86:20: note: previously declared as:
extern-redecl.c:86:20:    int extern b_ctx_conflict
extern-redecl.c:107:6: error: symbol 'sibling' redeclared with different type (different base types):
extern-redecl.c:107:6:    long extern [addressable] [signed] [toplevel] sibling( ... )
extern-redecl.c:106:39: note: previously declared as:
extern-redecl.c:106:39:    void extern [addressable] [toplevel] sibling( ... )
extern-redecl.c:110:6: error: symbol 'ctx_attr' redeclared with different type (different base types):
extern-redecl.c:110:6:    long extern [addressable] [signed] [toplevel] ctx_attr( ... )
extern-redecl.c:109:6: note: previously declared as:
extern-redecl.c:109:6:    void extern [addressable] [toplevel] ctx_attr( ... )
extern-redecl.c:113:6: error: symbol 'fmt_attr' redeclared with different type (different type sizes):
extern-redecl.c:113:6:    long extern [addressable] [signed] [toplevel] fmt_attr( ... )
extern-redecl.c:112:43: note: previously declared as:
extern-redecl.c:112:43:    int extern [addressable] [signed] [toplevel] fmt_attr( ... )
 * check-error-end
 */
