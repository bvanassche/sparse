#define __user __attribute__((noderef, address_space(__user)))
#define __as1 __attribute__((address_space(1)))

extern int gx;
void vf(void);
void take_lock(void) __attribute__((context(lock, 0, 1)));
void drop_lock(void) __attribute__((context(lock, 1, 0)));
static inline int h_inl(void) { return 0; }
static inline void h_lock(void) __attribute__((context(lock, 0, 1))) {}

/* Parse-time checks on nested typeof(type-name) */
struct s_bf {
	typeof(typeof(gx)) bf : 3;
};
typedef typeof(typeof(gx)) __attribute__((mode(QI))) qi_t;
_Static_assert(sizeof(qi_t) == 1, "qi");

typedef typeof(typeof(gx)) __attribute__((bitwise)) bw_t;
static bw_t f_bw(int x)
{
	return x;
}

void f_vp(typeof(typeof(vf())));
static void g_vp(void)
{
	f_vp();
}

typeof(typeof(vf)) f1_decl;
typeof(typeof(vf)) f_nr __attribute__((noreturn));
static void g_nr(int c)
{
	take_lock();
	if (c) {
		drop_lock();
		f_nr();
	}
	drop_lock();
}

/* Address space, noderef, context, and aligned on non-deferred & deferred nested typeof */
static int t1(typeof(typeof(gx) __user) *p) { return *p; }
static int *t2(typeof(typeof(gx) __user) *p) { return p; }
static int *t3(typeof(typeof(gx) __as1) *p) { return p; }
static int *t4(typeof_unqual(typeof(gx) __user) *p) { return p; }

static int (*d1(typeof(typeof(&h_inl) __user) *p))(void) { return *p; }
static int (**d2(typeof(typeof(&h_inl) __user) *p))(void) { return p; }
static int (**d3(typeof(typeof(&h_inl) __as1) *p))(void) { return p; }
static int (**d4(typeof_unqual(typeof(&h_inl) __user) *p))(void) { return p; }

typeof(typeof(take_lock) __attribute__((context(lock, 0, 1)))) lock_decl;
static void f_ctx1(void) { lock_decl(); }
typeof(typeof(h_lock) __attribute__((context(lock, 0, 1)))) lock_decl2;
static void f_ctx2(void) { lock_decl2(); }

static void f_align(void)
{
	typeof(typeof(gx) __attribute__((aligned(64)))) v1;
	_Static_assert(_Alignof(v1) == 64, "v1");
	_Alignas(typeof(typeof(gx) __attribute__((aligned(64))))) int x1;
	_Static_assert(_Alignof(x1) == 64, "x1");
	typeof(typeof(&h_inl) __attribute__((aligned(64)))) v2;
	_Static_assert(_Alignof(v2) == 64, "v2");
	_Alignas(typeof(typeof(&h_inl) __attribute__((aligned(64))))) int x2;
	_Static_assert(_Alignof(x2) == 64, "x2");
}

/* Packed struct & decayed array param alignment on deferred typeof */
struct __attribute__((packed)) p_def {
	char c;
	typeof(typeof(&h_inl) __attribute__((aligned(16)))) m;
};
_Static_assert(__builtin_offsetof(struct p_def, m) == 1, "p_def off");
_Static_assert(sizeof(struct p_def) == 1 + sizeof(void *), "p_def sz");

static void f_arr_def(typeof(__attribute__((aligned(64))) typeof(&h_inl)[10]) a)
{
	_Static_assert(_Alignof(a) == _Alignof(void *), "arr_def align");
	(void)a;
}

/* MOD_SAFE, MOD_ALIGNED, MOD_UNUSED on deferred typeof */
static void f_safe_def(typeof(typeof(&h_inl) * __attribute__((safe))) p)
{
	if (p)
		(void)p;
}
_Static_assert(
	__builtin_has_attribute(typeof(typeof(h_inl()) __attribute__((aligned(16)))), aligned) == 1,
	"def aligned");
static typeof(typeof(&h_inl) __attribute__((unused))) u_def;
_Static_assert(__builtin_has_attribute(u_def, unused) == 1, "def unused");

/* Bitfield, mode, bitwise, and (void) param on deferred typeof */
static inline void h_void(void) {}
struct s_bf_def {
	typeof(typeof(h_inl())) bf : 3;
};
typedef typeof(typeof(h_inl())) __attribute__((mode(QI))) qi_def_t;
_Static_assert(sizeof(qi_def_t) == 1, "qi_def");
typedef typeof(typeof(h_inl())) __attribute__((bitwise)) bw_def_t;
static bw_def_t f_bw_def(int x)
{
	return x;
}
void f_vp_def(typeof(typeof(h_void())));
static void g_vp_def(void)
{
	f_vp_def();
}

/* Shared deferred void typedef and deferred noreturn attribute */
typedef typeof(typeof(h_void())) my_void_t;
void f_sv1(my_void_t);
void f_sv2(my_void_t);
static void g_sv(void)
{
	f_sv1();
	f_sv2();
}

typeof(typeof(h_void)) f_nr_def __attribute__((noreturn));
static void g_nr_def(int c)
{
	take_lock();
	if (c) {
		drop_lock();
		f_nr_def();
	}
	drop_lock();
}

typeof(typeof(h_void)) fn_init_def = 0;

/* Function definitions returning typeof(<void-expr>) */
typedef typeof(typeof(h_void())) my_void_ret_t;
static typeof(h_void()) ret_void_single(void)
{
	return;
}
static typeof(typeof(h_void())) ret_void_nested(void)
{
	return;
}
static my_void_ret_t ret_void_td(void)
{
	return;
}

/* Calling pointers to deferred typeof functions */
typedef typeof(typeof(h_void)) my_fn_t;
extern typeof(typeof(h_void)) *fp_ext_call;
extern my_fn_t *fp_td_call;
static void call_deferred_fnptrs(typeof(typeof(h_void)) *fp_param,
				 my_fn_t **fpp)
{
	fp_ext_call();
	fp_td_call();
	fp_param();
	(*fpp)();
}

/* Block-scope deferred fn inheriting noreturn, enum shadow, static/shadow */
extern void my_die(void) __attribute__((noreturn));
static void blk_inherit_nr(int c)
{
	take_lock();
	if (c) {
		typeof(typeof(h_void)) my_die;
		drop_lock();
		my_die();
	}
	drop_lock();
}

enum { blk_enum_sym = 2 };
static void blk_shadow_enum(void)
{
	typeof(typeof(h_void)) blk_enum_sym;
	blk_enum_sym();
}

static int blk_static_sh(int x)
{
	return x;
}
static void blk_shadow_static(void)
{
	int blk_static_sh = 0;
	(void)blk_static_sh;
	{
		typeof(typeof(h_void)) blk_static_sh;
		blk_static_sh();
	}
}

static void blk_static_iso(void)
{
}
static inline int h_int_arg(int x)
{
	return x;
}
static void blk_iso_both(void)
{
	{
		typeof(typeof(h_void)) blk_static_iso;
		blk_static_iso();
	}
	{
		int blk_static_iso = 0;
		(void)blk_static_iso;
		{
			typeof(typeof(h_int_arg)) blk_static_iso;
			(void)blk_static_iso(1);
		}
	}
}

/* __attribute__((noreturn)) on pointers to deferred typeof functions */
extern typeof(typeof(h_void)) *fp_nr_post __attribute__((noreturn));
extern __attribute__((noreturn)) typeof(typeof(h_void)) *fp_nr_pre;
static void test_fnptr_nr(void)
{
	fp_nr_post = &h_void;
	fp_nr_pre = &h_void;
}

/* C11/C23 typedef redeclarations involving deferred nested typeof */
typedef typeof(typeof(&h_inl)) td_redecl_a;
typedef typeof(typeof(&h_inl)) td_redecl_a;
typedef int td_redecl_b;
typedef typeof(typeof(h_inl())) td_redecl_b;
typedef typeof(typeof(h_inl())) td_redecl_c;
typedef int td_redecl_c;

/* __builtin_has_attribute on pointers to deferred typeof functions */
extern typeof(typeof(h_void)) *fp_ha_nr __attribute__((noreturn));
extern typeof(typeof(h_inl)) *fp_ha_pure __attribute__((pure));
extern typeof(typeof(h_inl)) *fp_ha_const __attribute__((const));
_Static_assert(__builtin_has_attribute(fp_ha_nr, noreturn), "fp_ha_nr");
_Static_assert(__builtin_has_attribute(fp_ha_pure, pure), "fp_ha_pure");
_Static_assert(__builtin_has_attribute(fp_ha_const, const), "fp_ha_const");

/* Post-declarator fnptr attributes in members, params, wrappers, typenames */
typedef typeof(typeof(&h_void)) fp_addr_t;
typedef typeof(typeof(h_void)) *fp_raw_t;
typedef typeof(fp_raw_t) fp_wrap_t;
struct s_fnptr_nr {
	fp_addr_t m_nr __attribute__((noreturn));
	fp_addr_t m_plain;
};
static void take_fp_nr(fp_addr_t p_nr __attribute__((noreturn)),
		       fp_addr_t p_plain)
{
	p_nr = h_void;
	p_plain = h_void;
}
extern fp_wrap_t fp_w_nr __attribute__((noreturn));
extern fp_wrap_t fp_w_plain;
static void test_fp_nr_all(void)
{
	struct s_fnptr_nr s;

	s.m_nr = h_void;
	s.m_plain = h_void;
	fp_w_nr = h_void;
	fp_w_plain = h_void;
	_Static_assert(__builtin_has_attribute(fp_w_nr, noreturn), "fp_w_nr");
	_Static_assert(!__builtin_has_attribute(fp_w_plain, noreturn),
		       "fp_w_plain");
	_Static_assert(__builtin_has_attribute(
		typeof(fp_addr_t __attribute__((noreturn))), noreturn),
		"typename_nr");
}

/* Extern deferred typeof with initializer warns once */
extern typeof(typeof(h_void)) fei_once = 0;

/* Deferred aligned pointee must not leak alignment onto SYM_PTR */
typedef typeof((void)&h_void, 0) __attribute__((aligned(64))) defer64_t;
typedef typeof(defer64_t) *dp64_t;
typedef const typeof(defer64_t) *cdp64_t;
static void *dp64_to_void(dp64_t p) { return p; }
static void *cdp64_drop_const(cdp64_t p) { return p; }
struct dp64_local { char c; dp64_t p; cdp64_t cp; };
_Static_assert(_Alignof(dp64_t) == _Alignof(void *), "dp64 align");
_Static_assert(_Alignof(cdp64_t) == _Alignof(void *), "cdp64 align");
_Static_assert(sizeof(struct dp64_local) == 3 * sizeof(void *), "dp64 local");

/* File-scope bitwise typedef in static inline preserves identity */
typedef typeof(typeof((void)&h_inl, (unsigned int)0)) __attribute__((bitwise)) fs_bw_t;
extern fs_bw_t g_fs_bw;
static inline void use_fs_bw(void)
{
	fs_bw_t a = g_fs_bw;
	(void)a;
}
static void *p_use_fs_bw = &use_fs_bw;

/* Typedef deferred_f_modifiers propagates to declarations */
typedef typeof(typeof(&h_void)) defer_fp_nr_t __attribute__((noreturn));
extern defer_fp_nr_t fp_td_nr;
extern void (*fp_td_nr)(void) __attribute__((noreturn));

/*
 * check-name: typeof-nested-attrs
 * check-command: sparse -std=gnu23 -Wdecl -Wbitwise -Wcontext $file
 *
 * check-error-start
typeof-nested-attrs.c:280:31: warning: symbol with external linkage has initializer
typeof-nested-attrs.c:21:16: warning: incorrect type in return expression (different base types)
typeof-nested-attrs.c:21:16:    expected restricted bw_t
typeof-nested-attrs.c:21:16:    got int x
typeof-nested-attrs.c:44:55: warning: incorrect type in return expression (different address spaces)
typeof-nested-attrs.c:44:55:    expected int *
typeof-nested-attrs.c:44:55:    got int [noderef] __user *[signed] p
typeof-nested-attrs.c:45:54: warning: incorrect type in return expression (different address spaces)
typeof-nested-attrs.c:45:54:    expected int *
typeof-nested-attrs.c:45:54:    got int <asn:1> *[signed] p
typeof-nested-attrs.c:46:62: warning: incorrect type in return expression (different modifiers)
typeof-nested-attrs.c:46:62:    expected int *
typeof-nested-attrs.c:46:62:    got int [noderef] *[signed] p
typeof-nested-attrs.c:49:68: warning: incorrect type in return expression (different address spaces)
typeof-nested-attrs.c:49:68:    expected int ( ** )( ... )
typeof-nested-attrs.c:49:68:    got int ( *[noderef] __user *p )( ... )
typeof-nested-attrs.c:50:67: warning: incorrect type in return expression (different address spaces)
typeof-nested-attrs.c:50:67:    expected int ( ** )( ... )
typeof-nested-attrs.c:50:67:    got int ( *<asn:1> *p )( ... )
typeof-nested-attrs.c:51:75: warning: incorrect type in return expression (different modifiers)
typeof-nested-attrs.c:51:75:    expected int ( ** )( ... )
typeof-nested-attrs.c:51:75:    got int ( *[noderef] *p )( ... )
typeof-nested-attrs.c:87:13: warning: testing a 'safe expression'
typeof-nested-attrs.c:106:16: warning: incorrect type in return expression (different base types)
typeof-nested-attrs.c:106:16:    expected restricted bw_def_t
typeof-nested-attrs.c:106:16:    got int x
typeof-nested-attrs.c:135:24: warning: symbol with external linkage has initializer
typeof-nested-attrs.c:135:38: warning: incorrect type in initializer (invalid types)
typeof-nested-attrs.c:135:38:    expected void [addressable] [toplevel] fn_init_def( ... )
typeof-nested-attrs.c:135:38:    got int
typeof-nested-attrs.c:227:20: warning: incorrect type in assignment (different modifiers)
typeof-nested-attrs.c:227:20:    expected void ( [noreturn] *extern [addressable] [toplevel] fp_nr_post )( ... )
typeof-nested-attrs.c:227:20:    got void ( * )( ... )
typeof-nested-attrs.c:228:19: warning: incorrect type in assignment (different modifiers)
typeof-nested-attrs.c:228:19:    expected void ( [noreturn] *extern [addressable] [toplevel] fp_nr_pre )( ... )
typeof-nested-attrs.c:228:19:    got void ( * )( ... )
typeof-nested-attrs.c:258:14: warning: incorrect type in assignment (different modifiers)
typeof-nested-attrs.c:258:14:    expected void ( [noreturn] *[usertype] p_nr )( ... )
typeof-nested-attrs.c:258:14:    got void ( * )( ... )
typeof-nested-attrs.c:267:16: warning: incorrect type in assignment (different modifiers)
typeof-nested-attrs.c:267:16:    expected void ( [noreturn] *[usertype] m_nr )( ... )
typeof-nested-attrs.c:267:16:    got void ( * )( ... )
typeof-nested-attrs.c:269:17: warning: incorrect type in assignment (different modifiers)
typeof-nested-attrs.c:269:17:    expected void ( [noreturn] *extern [addressable] [toplevel] [usertype] fp_w_nr )( ... )
typeof-nested-attrs.c:269:17:    got void ( * )( ... )
typeof-nested-attrs.c:280:42: warning: incorrect type in initializer (invalid types)
typeof-nested-attrs.c:280:42:    expected void [addressable] [toplevel] fei_once( ... )
typeof-nested-attrs.c:280:42:    got int
typeof-nested-attrs.c:287:51: warning: incorrect type in return expression (different modifiers)
typeof-nested-attrs.c:287:51:    expected void *
typeof-nested-attrs.c:287:51:    got int const *[usertype] p
typeof-nested-attrs.c:43:55: warning: dereference of noderef expression
typeof-nested-attrs.c:48:68: warning: dereference of noderef expression
typeof-nested-attrs.c:54:13: warning: context imbalance in 'f_ctx1' - wrong count at exit
typeof-nested-attrs.c:56:13: warning: context imbalance in 'f_ctx2' - wrong count at exit
 * check-error-end
 */
