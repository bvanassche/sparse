void vf(void);
static inline void vf_inl(void) {}
int h_blk(int);
int h_blk_def(int);

static void g_blk(void)
{
	typeof(typeof(vf)) h_blk;
	h_blk();
}

static void g_blk_def(void)
{
	typeof(typeof(vf_inl)) h_blk_def;
	h_blk_def();
}

static void g_vobj(void)
{
	typeof(typeof(vf())) vobj;
	(void)&vobj;
}

static void g_vobj_def(void)
{
	typeof(typeof(vf_inl())) vobj_def;
	(void)&vobj_def;
}

typedef typeof(typeof(vf_inl())) my_void_t;
typedef typeof(typeof(vf_inl)) my_fn_t;
int c_multi1(int), c_multi2(int), c_td1(int), c_td2(int);

static void g_shared(void)
{
	typeof(typeof(vf_inl())) v1, v2;
	my_void_t v3;
	my_void_t v4;
	typeof(typeof(vf_inl)) c_multi1, c_multi2;
	my_fn_t c_td1;
	my_fn_t c_td2;
	(void)&v1; (void)&v2; (void)&v3; (void)&v4;
	c_multi1(); c_multi2(); c_td1(); c_td2();
}

void f_v_ok(my_void_t);
void f_v_bad(my_void_t, int);
void f_var_bad(typeof(typeof(vf_inl())), ...);

_Alignas(16) typeof(typeof(vf_inl)) f_alignas;
_Thread_local typeof(typeof(vf_inl)) f_tls;
constexpr typeof(typeof(vf_inl)) f_ce;
constexpr typeof(typeof(vf_inl)) f_ce_init = 0;

static void b_cb1(void) { typeof(typeof(vf_inl)) cb_d1; cb_d1(); }
static void b_cb2(void) { extern int cb_d1(int); cb_d1(1); }
static void b_cb3(void) { extern int cb_d2(int); cb_d2(1); }
static void b_cb4(void) { typeof(typeof(vf_inl)) cb_d2; cb_d2(); }
static void b_cb5(void) { typeof(typeof(vf_inl)) cb_d3; cb_d3(); }
int cb_d3(int);

/* Invalid deferred void params in fnptrs, callbacks, typedefs, structs, locals */
void (*fp_bad_void_nonext)(my_void_t, int);
extern void (*fp_bad_void_ext)(my_void_t, int);
extern void f_bad_void_cb(void (*cb)(my_void_t, int));
typedef void fn_bad_void_td(my_void_t, int);
struct s_bad_void {
	void (*cb)(my_void_t, int);
};
static int fn_local_bad_void(void)
{
	void (*local_cb)(my_void_t, int);
	(void)local_cb;
	return 0;
}

/* Conflicting deferred typeof typedef redeclarations */
static inline int i_inl(void) { return 0; }
static inline double d_inl(void) { return 0; }
typedef double td_bad_redecl1;
typedef typeof(typeof(i_inl())) td_bad_redecl1;
typedef typeof(typeof(i_inl())) td_bad_redecl2;
typedef double td_bad_redecl2;

/* Invalid bitwise, mode, and function-local struct bitfields on deferred typeof */
typedef typeof(typeof(d_inl())) __attribute__((bitwise)) bad_bw_td;
typedef typeof(typeof(vf_inl())) __attribute__((mode(HI))) bad_mode_td;
extern typeof(typeof(d_inl())) __attribute__((bitwise)) bad_ext_bw;
struct s_bad_attr {
	typeof(typeof(d_inl())) __attribute__((bitwise)) bad_mem_bw;
	typeof(typeof(vf_inl())) __attribute__((mode(HI))) bad_mem_mode;
};
static void fn_local_bad_bf(void)
{
	struct local_bf {
		typeof(typeof(d_inl())) bad_dbl : 3;
		typeof(typeof(i_inl())) one_bit : 1;
	};
}

typedef typeof(typeof(0)) __attribute__((bitwise, mode(HI))) bad_bw_mode_defer;
typeof(0) __attribute__((bitwise, mode(HI))) bad_bw_mode_direct;

/*
 * check-name: typeof-nested-errors
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
typeof-nested-errors.c:20:34: error: void declaration
typeof-nested-errors.c:101:79: error: don't know how to apply mode to restricted int
typeof-nested-errors.c:26:34: error: void declaration
typeof-nested-errors.c:36:34: error: void declaration
typeof-nested-errors.c:36:38: error: void declaration
typeof-nested-errors.c:37:19: error: void declaration
typeof-nested-errors.c:38:19: error: void declaration
typeof-nested-errors.c:52:34: error: function 'f_ce' cannot be declared constexpr
typeof-nested-errors.c:53:34: error: function 'f_ce_init' cannot be declared constexpr
typeof-nested-errors.c:102:64: error: don't know how to apply mode to restricted int
typeof-nested-errors.c:8:28: error: symbol 'h_blk' redeclared with different type (different argument counts):
typeof-nested-errors.c:8:28:    void extern h_blk( ... )
typeof-nested-errors.c:3:5: note: previously declared as:
typeof-nested-errors.c:3:5:    int extern [addressable] [signed] [toplevel] h_blk( ... )
typeof-nested-errors.c:14:32: error: symbol 'h_blk_def' redeclared with different type (different argument counts):
typeof-nested-errors.c:14:32:    void extern h_blk_def( ... )
typeof-nested-errors.c:4:5: note: previously declared as:
typeof-nested-errors.c:4:5:    int extern [addressable] [signed] [toplevel] h_blk_def( ... )
typeof-nested-errors.c:39:32: error: symbol 'c_multi1' redeclared with different type (different argument counts):
typeof-nested-errors.c:39:32:    void extern c_multi1( ... )
typeof-nested-errors.c:32:5: note: previously declared as:
typeof-nested-errors.c:32:5:    int extern [addressable] [signed] [toplevel] c_multi1( ... )
typeof-nested-errors.c:39:42: error: symbol 'c_multi2' redeclared with different type (different argument counts):
typeof-nested-errors.c:39:42:    void extern c_multi2( ... )
typeof-nested-errors.c:32:20: note: previously declared as:
typeof-nested-errors.c:32:20:    int extern [addressable] [signed] [toplevel] c_multi2( ... )
typeof-nested-errors.c:40:17: error: symbol 'c_td1' redeclared with different type (different argument counts):
typeof-nested-errors.c:40:17:    void extern [usertype] c_td1( ... )
typeof-nested-errors.c:32:35: note: previously declared as:
typeof-nested-errors.c:32:35:    int extern [addressable] [signed] [toplevel] c_td1( ... )
typeof-nested-errors.c:41:17: error: symbol 'c_td2' redeclared with different type (different argument counts):
typeof-nested-errors.c:41:17:    void extern [usertype] c_td2( ... )
typeof-nested-errors.c:32:47: note: previously declared as:
typeof-nested-errors.c:32:47:    int extern [addressable] [signed] [toplevel] c_td2( ... )
typeof-nested-errors.c:47:14: error: 'void' must be the only parameter
typeof-nested-errors.c:48:16: error: 'void' must be the only parameter
typeof-nested-errors.c:50:37: error: alignment specified for function 'f_alignas'
typeof-nested-errors.c:51:38: error: function 'f_tls' cannot be thread-local
typeof-nested-errors.c:56:38: error: symbol 'cb_d1' redeclared with different type (different argument counts):
typeof-nested-errors.c:56:38:    int extern [signed] cb_d1( ... )
typeof-nested-errors.c:55:50: note: previously declared as:
typeof-nested-errors.c:55:50:    void extern cb_d1( ... )
typeof-nested-errors.c:58:50: error: symbol 'cb_d2' redeclared with different type (different argument counts):
typeof-nested-errors.c:58:50:    void extern cb_d2( ... )
typeof-nested-errors.c:57:38: note: previously declared as:
typeof-nested-errors.c:57:38:    int extern [signed] cb_d2( ... )
typeof-nested-errors.c:60:5: error: symbol 'cb_d3' redeclared with different type (different argument counts):
typeof-nested-errors.c:60:5:    int extern [addressable] [signed] [toplevel] cb_d3( ... )
typeof-nested-errors.c:59:50: note: previously declared as:
typeof-nested-errors.c:59:50:    void extern cb_d3( ... )
typeof-nested-errors.c:63:28: error: 'void' must be the only parameter
typeof-nested-errors.c:64:32: error: 'void' must be the only parameter
typeof-nested-errors.c:65:38: error: 'void' must be the only parameter
typeof-nested-errors.c:66:29: error: 'void' must be the only parameter
typeof-nested-errors.c:68:20: error: 'void' must be the only parameter
typeof-nested-errors.c:72:26: error: 'void' must be the only parameter
typeof-nested-errors.c:81:33: error: symbol 'td_bad_redecl1' redeclared with different type (different base types):
typeof-nested-errors.c:81:33:    int [usertype] td_bad_redecl1
typeof-nested-errors.c:80:16: note: previously declared as:
typeof-nested-errors.c:80:16:    double [usertype] td_bad_redecl1
typeof-nested-errors.c:83:16: error: symbol 'td_bad_redecl2' redeclared with different type (different base types):
typeof-nested-errors.c:83:16:    double [usertype] td_bad_redecl2
typeof-nested-errors.c:82:33: note: previously declared as:
typeof-nested-errors.c:82:33:    int [usertype] td_bad_redecl2
typeof-nested-errors.c:86:58: error: invalid modifier
typeof-nested-errors.c:87:71: error: don't know how to apply mode to void
typeof-nested-errors.c:88:57: error: invalid modifier
typeof-nested-errors.c:90:58: error: invalid modifier
typeof-nested-errors.c:91:72: error: don't know how to apply mode to void
typeof-nested-errors.c:96:49: error: invalid bitfield specifier for type double.
typeof-nested-errors.c:97:52: error: dubious one-bit signed bitfield
 * check-error-end
 */
