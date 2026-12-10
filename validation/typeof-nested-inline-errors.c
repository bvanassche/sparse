/*
 * Verify deferred typeof diagnostics inside static inline functions and
 * block scopes:
 * - block-scope deferred typeof(typeof(fn)) extern conflicts resolved during
 *   evaluate_statement() (even when an uncalled inline holds the other decl),
 * - bitfield, bitwise, mode, callback void-param, and inline definition
 *   void-param errors inside static inline functions,
 * - self-referential typeof(char[1 + sizeof/alignof(member)]) rejected as
 *   recursive typeof,
 * - conflicting context-dependent block-scope typedefs diagnosed in both
 *   declaration orders while valid va_start/return controls stay error-free.
 */
#define __bitwise __attribute__((bitwise))

static inline double d_inl(void) { return 0.0; }
static inline void vf(void) {}
static inline int ifn(int x) { return x; }

static inline void u_mix(void)
{
	typeof(typeof(vf)) mix;
	mix();
}

void g_mix(void)
{
	typeof(typeof(ifn)) mix;
	(void)mix(1);
}

typedef typeof(typeof(vf())) my_void_t;

static inline int inl_bad_decls(void)
{
	struct LocalBad { typeof(typeof(d_inl())) bf : 3; };
	typedef typeof(typeof(d_inl())) __bitwise local_bw;
	typedef typeof(typeof(d_inl())) __attribute__((mode(HI))) local_mode;
	typedef void (*local_cb)(my_void_t, int);
	return 1;
}

int call_inl_bad(void) { return inl_bad_decls(); }

static inline void unused_bad_void(typeof(typeof(vf())), int x) { (void)x; }

struct SelfSizeof {
	typeof(char[1 + sizeof(((struct SelfSizeof *)0)->a)]) a;
};
struct SelfAlignof {
	typeof(char[1 + _Alignof(((struct SelfAlignof *)0)->a)]) a;
};
struct SelfSizeof g_ss;
struct SelfAlignof g_sa;

int use_self(void)
{
	return (int)(sizeof(g_ss.a) + sizeof(g_sa.a));
}

static inline int h_ctx(void) { return 0; }

void ctx_td_conflict(int n)
{
	typedef typeof(typeof(({ n; }))) T1;
	typedef double T1;
	typedef double T2;
	typedef typeof(typeof(({ n; }))) T2;
}

static inline void ctx_td_inline(int n)
{
	typedef typeof(typeof(n + h_ctx())) U1;
	typedef double U1;
}

void call_ctx_td_inline(void) { ctx_td_inline(1); }

int ctx_td_va_ok(int n, ...)
{
	__builtin_va_list ap;
	typedef typeof(typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; }))) Tva;
	typedef int Tva;
	return 0;
}

int ctx_td_ret_ok(int n)
{
	typedef typeof(typeof(({ if (n) return 1; 0; }))) Tret;
	typedef int Tret;
	return 0;
}

/* Unexamined static inline returning deferred void must allow bare return; */
static inline typeof(typeof((void)&vf, (void)0)) ret_void_defer_fn(void)
{
	typedef typeof(typeof(({ return; 1; }))) Tv;
	typedef int Tv;
}

/* Address-taken static inline emits deferred bitfield/bitwise/mode errors once */
static inline int addr_taken_err_inline(void)
{
	struct S_at { typeof(typeof(d_inl())) a : 2; } s;
	typedef typeof(typeof(d_inl())) __bitwise bw_at;
	typedef typeof(typeof(d_inl())) __attribute__((mode(HI))) m_at;
	(void)sizeof(s);
	return (int)(sizeof(bw_at) + sizeof(m_at));
}
static void *p_addr_taken_err_inline = &addr_taken_err_inline;

/* Deferred SYM_NODE errors inside uncalled and address-taken static inline */
static inline void unused_node_errs(void)
{
	constexpr typeof(typeof((void)&vf, 0)) x;
	_Thread_local typeof(typeof((void)&vf, 0)) y;
	typeof(typeof((void)&vf, (void)0)) z;
	_Alignas(16) typeof(typeof(vf)) f;
	_Thread_local typeof(typeof(vf)) g;
	constexpr typeof(typeof(vf)) k;
}

static inline void taken_node_errs(void)
{
	constexpr typeof(typeof((void)&vf, 0)) x2;
	_Thread_local typeof(typeof((void)&vf, 0)) y2;
	typeof(typeof((void)&vf, (void)0)) z2;
	_Alignas(16) typeof(typeof(vf)) f2;
	_Thread_local typeof(typeof(vf)) g2;
	constexpr typeof(typeof(vf)) k2;
}
static void *p_taken_node_errs = &taken_node_errs;

/* Conflicting block-scope deferred externs inside uncalled static inlines */
static inline double dfn(double x) { return x; }
static inline void uncalled_ext1(void)
{
	typeof(typeof(ifn)) blk_conf;
	(void)&blk_conf;
}
static inline void uncalled_ext2(void)
{
	typeof(typeof(dfn)) blk_conf;
	(void)&blk_conf;
}

/*
 * check-name: typeof-nested-inline-errors
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
typeof-nested-inline-errors.c:47:25: error: recursive typeof
typeof-nested-inline-errors.c:47:23: error: bad constant expression type
typeof-nested-inline-errors.c:50:25: error: recursive typeof
typeof-nested-inline-errors.c:50:23: error: bad constant expression type
typeof-nested-inline-errors.c:103:49: error: invalid bitfield specifier for type double.
typeof-nested-inline-errors.c:104:51: error: invalid modifier
typeof-nested-inline-errors.c:105:71: error: don't know how to apply mode to double
typeof-nested-inline-errors.c:124:48: error: constexpr variable 'x2' without initializer
typeof-nested-inline-errors.c:125:52: error: thread-local variable 'y2' at block scope must be 'static' or 'extern'
typeof-nested-inline-errors.c:126:44: error: void declaration
typeof-nested-inline-errors.c:27:29: error: symbol 'mix' redeclared with different type (different argument counts):
typeof-nested-inline-errors.c:27:29:    int extern [signed] mix( ... )
typeof-nested-inline-errors.c:21:28: note: previously declared as:
typeof-nested-inline-errors.c:21:28:    void extern mix( ... )
typeof-nested-inline-errors.c:35:54: error: invalid bitfield specifier for type double.
typeof-nested-inline-errors.c:36:51: error: invalid modifier
typeof-nested-inline-errors.c:37:77: error: don't know how to apply mode to double
typeof-nested-inline-errors.c:38:34: error: 'void' must be the only parameter
typeof-nested-inline-errors.c:44:36: error: 'void' must be the only parameter
typeof-nested-inline-errors.c:65:24: error: symbol 'T1' redeclared with different type (different base types):
typeof-nested-inline-errors.c:65:24:    double [usertype] T1
typeof-nested-inline-errors.c:64:42: note: previously declared as:
typeof-nested-inline-errors.c:64:42:    int [usertype] T1
typeof-nested-inline-errors.c:67:42: error: symbol 'T2' redeclared with different type (different base types):
typeof-nested-inline-errors.c:67:42:    int [usertype] T2
typeof-nested-inline-errors.c:66:24: note: previously declared as:
typeof-nested-inline-errors.c:66:24:    double [usertype] T2
typeof-nested-inline-errors.c:73:24: error: symbol 'U1' redeclared with different type (different base types):
typeof-nested-inline-errors.c:73:24:    double [usertype] U1
typeof-nested-inline-errors.c:72:45: note: previously declared as:
typeof-nested-inline-errors.c:72:45:    int [usertype] U1
typeof-nested-inline-errors.c:114:48: error: constexpr variable 'x' without initializer
typeof-nested-inline-errors.c:115:52: error: thread-local variable 'y' at block scope must be 'static' or 'extern'
typeof-nested-inline-errors.c:116:44: error: void declaration
typeof-nested-inline-errors.c:117:41: error: alignment specified for function 'f'
typeof-nested-inline-errors.c:118:42: error: function 'g' cannot be thread-local
typeof-nested-inline-errors.c:119:38: error: function 'k' cannot be declared constexpr
typeof-nested-inline-errors.c:127:41: error: alignment specified for function 'f2'
typeof-nested-inline-errors.c:128:42: error: function 'g2' cannot be thread-local
typeof-nested-inline-errors.c:129:38: error: function 'k2' cannot be declared constexpr
typeof-nested-inline-errors.c:142:29: error: symbol 'blk_conf' redeclared with different type (incompatible argument 1 (different base types)):
typeof-nested-inline-errors.c:142:29:    double extern blk_conf( ... )
typeof-nested-inline-errors.c:137:29: note: previously declared as:
typeof-nested-inline-errors.c:137:29:    int extern [signed] blk_conf( ... )
 * check-error-end
 */
