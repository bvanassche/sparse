#if !__has_attribute(overloadable)
#error "__has_attribute(overloadable) must be 1"
#endif
#if !__has_attribute(__overloadable__)
#error "__has_attribute(__overloadable__) must be 1"
#endif
#if !__has_c_attribute(clang::overloadable)
#error "__has_c_attribute(clang::overloadable) must be 1"
#endif
#if !__has_extension(overloadable_unmarked)
#error "__has_extension(overloadable_unmarked) must be 1"
#endif

#define __percpu __attribute__((noderef, address_space(__percpu)))

/* 1. Kernel context_lock_struct pattern with thread-safety attributes */
#define context_lock_struct(name) \
	struct __attribute__((capability(#name))) name; \
	static inline void __acquire_ctx_lock(const struct name *var) \
		__attribute__((overloadable, no_thread_safety_analysis, acquire_capability(var))) { } \
	static inline void __release_ctx_lock(const struct name *var) \
		__attribute__((overloadable, no_thread_safety_analysis, release_capability(var))) { } \
	static inline _Bool __try_acquire_ctx_lock(const struct name *var, _Bool ret) \
		__attribute__((overloadable, no_thread_safety_analysis, try_acquire_capability(1, var))) \
	{ return ret; } \
	struct name

context_lock_struct(spinlock) { int raw; };
context_lock_struct(mutex) { int raw; };
context_lock_struct(rwsem) { int raw; };

struct obj {
	struct spinlock slock;
	struct mutex mlock;
	int a __attribute__((guarded_by(&slock)));
	int b __attribute__((guarded_by(&mlock)));
};

static void test_ctx_locks(struct obj *o)
{
	__acquire_ctx_lock(&o->slock);
	o->a = 1;
	o->b = 2; /* warn: requires mlock, not slock */
	__release_ctx_lock(&o->slock);

	if (__try_acquire_ctx_lock(&o->mlock, 1)) {
		o->b = 3;
		__release_ctx_lock(&o->mlock);
	}
}

/* 2. Kernel to_spi_device pattern (const / non-const / void *) */
struct device { int x; };
struct spi_device { struct device dev; };

static inline __attribute__((__overloadable__)) struct spi_device *
to_spi_device(struct device *dev) { return (struct spi_device *)dev; }

static inline __attribute__((__overloadable__)) struct spi_device *
to_spi_device(void *dev) { return (struct spi_device *)dev; }

static inline __attribute__((__overloadable__)) const struct spi_device *
to_spi_device(const struct device *dev) { return (const struct spi_device *)dev; }

static void test_spi(struct device *d, const struct device *cd, void *vp)
{
	_Static_assert(__builtin_types_compatible_p(__typeof__(to_spi_device(d)), struct spi_device *), "non-const");
	_Static_assert(__builtin_types_compatible_p(__typeof__(to_spi_device(cd)), const struct spi_device *), "const");
	_Static_assert(__builtin_types_compatible_p(__typeof__(to_spi_device(vp)), struct spi_device *), "void*");
	_Static_assert(__builtin_types_compatible_p(__typeof__(to_spi_device((void *)0)), struct spi_device *), "NULL");
}

/* 3. Kernel __percpu address space + lock_returned pattern */
context_lock_struct(local_lock) { int v; };
context_lock_struct(local_trylock) { int v; };

static inline struct local_lock *__this_cpu_ll(struct local_lock __percpu *base)
	__attribute__((lock_returned(base), overloadable))
{
	return (struct local_lock __attribute__((force)) *)base;
}

static inline struct local_trylock *__this_cpu_ll(struct local_trylock __percpu *base)
	__attribute__((lock_returned(base), overloadable))
{
	return (struct local_trylock __attribute__((force)) *)base;
}

static void test_percpu(struct local_lock __percpu *ll, struct local_trylock __percpu *lt)
{
	_Static_assert(__builtin_types_compatible_p(__typeof__(__this_cpu_ll(ll)), struct local_lock *), "ll");
	_Static_assert(__builtin_types_compatible_p(__typeof__(__this_cpu_ll(lt)), struct local_trylock *), "lt");
}

/* 4. Numeric promotions, conversions, variadic fallback, unmarked overload, C23 syntax */
static inline float __attribute__((overloadable)) tgsin(float x) { return x; }
static inline double __attribute__((overloadable)) tgsin(double x) { return x; }
static inline long double __attribute__((overloadable)) tgsin(long double x) { return x; }

static int unmarked_or_ov(int x);
static inline double __attribute__((overloadable)) unmarked_or_ov(double x) { return x; }
static int unmarked_or_ov(int x) { return x; }

[[clang::overloadable]] static inline int pick_int_or_var(int x) { return x; }
static inline double pick_int_or_var [[clang::overloadable]] (...) { return 0.0; }

static inline int ptr_vs_bool(void *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double ptr_vs_bool(_Bool b) __attribute__((overloadable)) { (void)b; return 0.0; }

static void test_ranking(void)
{
	short s = 1;
	int i = 2;
	float f = 1.0f;
	double d = 2.0;
	long double ld = 3.0L;
	struct device dev = { 0 };

	_Static_assert(__builtin_types_compatible_p(__typeof__(tgsin(f)), float), "float");
	_Static_assert(__builtin_types_compatible_p(__typeof__(tgsin(d)), double), "double");
	_Static_assert(__builtin_types_compatible_p(__typeof__(tgsin(ld)), long double), "ldouble");

	_Static_assert(__builtin_types_compatible_p(__typeof__(unmarked_or_ov(i)), int), "unmarked int");
	_Static_assert(__builtin_types_compatible_p(__typeof__(unmarked_or_ov(d)), double), "ov double");

	/* short promotes to int, beating variadic ... */
	_Static_assert(__builtin_types_compatible_p(__typeof__(pick_int_or_var(s)), int), "promo beats vararg");
	/* struct falls back to ... */
	_Static_assert(__builtin_types_compatible_p(__typeof__(pick_int_or_var(dev)), double), "struct to vararg");

	/* T* -> void* beats T* -> _Bool */
	_Static_assert(__builtin_types_compatible_p(__typeof__(ptr_vs_bool(&i)), int), "void* beats bool");

	/* Function pointer target resolution */
	double (*fp)(double) = unmarked_or_ov;
	int (*ip)(int) = &unmarked_or_ov;
	(void)fp;
	(void)ip;
}

/* 5. Fortify-style pass_dynamic_object_size + gnu_inline (no -Wdecl) + bitfield arg */
extern int my_memcmp(const void *p, const void *q, unsigned long size);
extern inline __attribute__((__gnu_inline__, __overloadable__))
int my_memcmp(const void * const __attribute__((__pass_dynamic_object_size__(0))) p,
	      const void * const __attribute__((__pass_dynamic_object_size__(0))) q,
	      unsigned long size)
{
	(void)p; (void)q; (void)size;
	return 0;
}

static inline int bf_pick(int x) __attribute__((overloadable)) { return x; }
static inline double bf_pick(unsigned long x) __attribute__((overloadable)) { return (double)x; }
static inline float bf_pick(unsigned short x) __attribute__((overloadable)) { return (float)x; }

static inline int bf_promo(int x) __attribute__((overloadable)) { return x; }
static inline double bf_promo(unsigned long x) __attribute__((overloadable)) { return (double)x; }

struct bf_hdr {
	unsigned short len:12;
	unsigned int wide:32;
	unsigned long big:40;
};

static int test_bitfield_and_fortify(const unsigned char *p, const char *q,
				     const struct bf_hdr *h)
{
	_Static_assert(__builtin_types_compatible_p(__typeof__(bf_pick(h->len)), float), "exact ushort");
	_Static_assert(__builtin_types_compatible_p(__typeof__(bf_promo(h->len)), int), "bitfield promotes to int");
	_Static_assert(__builtin_types_compatible_p(__typeof__(bf_pick(h->big)), double), "exact ulong");
	return my_memcmp(p, q, h->len);
}

#if __has_c_attribute(gnu::overloadable)
#error "__has_c_attribute(gnu::overloadable) must be 0"
#endif

/* 6. Distinct array-pointer dimensions */
static inline int arr_dim(int (*p)[3]) __attribute__((overloadable)) { (void)p; return 3; }
static inline double arr_dim(int (*p)[4]) __attribute__((overloadable)) { (void)p; return 4.0; }
static inline float arr_dim(int (*p)[]) __attribute__((overloadable)) { (void)p; return 0.0f; }

static void test_arr_dim(int (*a3)[3], int (*a4)[4], int (*au)[])
{
	_Static_assert(__builtin_types_compatible_p(__typeof__(arr_dim(a3)), int), "arr3");
	_Static_assert(__builtin_types_compatible_p(__typeof__(arr_dim(a4)), double), "arr4");
	_Static_assert(__builtin_types_compatible_p(__typeof__(arr_dim(au)), float), "arr_unsized");
}

/* 7. Qualifier subset, multilevel pointer, and _Atomic ranking */
static inline int qual_sub(const int *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double qual_sub(const volatile int *p) __attribute__((overloadable)) { (void)p; return 0.0; }

static inline int ml_qual(const int * const *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double ml_qual(const volatile int * const *p) __attribute__((overloadable)) { (void)p; return 0.0; }

static inline int atomic_vs_const(const int *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double atomic_vs_const(_Atomic int *p) __attribute__((overloadable)) { (void)p; return 0.0; }

static void test_qual_and_atomic(int *ip, const int **cipp, _Atomic int *ap)
{
	_Static_assert(__builtin_types_compatible_p(__typeof__(qual_sub(ip)), int), "const beats const volatile");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ml_qual(cipp)), int), "multilevel const beats const volatile");
	_Static_assert(__builtin_types_compatible_p(__typeof__(atomic_vs_const(ip)), int), "int* picks const int* over _Atomic int*");
	_Static_assert(__builtin_types_compatible_p(__typeof__(atomic_vs_const(ap)), double), "_Atomic int* picks exact _Atomic int*");
}

/* 8. Block-scope extern redeclaration & function pointer to non-pass_object_size overload */
extern int blk_ov(int x) __attribute__((overloadable));
extern double blk_ov(double x) __attribute__((overloadable));

static int test_blk_extern_and_fp(void)
{
	extern int blk_ov(int x) __attribute__((overloadable));
	int (*mc)(const void *, const void *, unsigned long) = my_memcmp;
	(void)mc;
	return blk_ov(1);
}

/* 9. Cross-scope struct tags must not alias by identifier */
struct scoped_tag { int a; };
static inline int take_tag(struct scoped_tag *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double take_tag(void *p) __attribute__((overloadable)) { (void)p; return 0.0; }

static void test_cross_scope_tag(struct scoped_tag *outer_p)
{
	_Static_assert(__builtin_types_compatible_p(__typeof__(take_tag(outer_p)), int), "outer tag");
	{
		struct scoped_tag { int b; };
		struct scoped_tag inner = { 0 };
		_Static_assert(__builtin_types_compatible_p(__typeof__(take_tag(&inner)), double),
			       "inner tag must not match outer tag");
	}
}

/* 10. _Atomic params, qualified fn-ptr returns, typedef array-ptr qualifiers */
static inline int ov_atomic_top(_Atomic int x) __attribute__((overloadable)) { return (int)x; }
static inline double ov_atomic_top(int x) __attribute__((overloadable)) { return (double)x; }
static inline int ov_afp(int (*f)(_Atomic int)) __attribute__((overloadable)) { (void)f; return 1; }
static inline double ov_afp(int (*f)(int)) __attribute__((overloadable)) { (void)f; return 0.0; }
static int ov_af1(_Atomic int x) { return (int)x; }
static int ov_af2(int x) { return x; }

static inline int ov_retq(const int (*f)(void)) __attribute__((overloadable)) { (void)f; return 1; }
static inline double ov_retq(int (*f)(void)) __attribute__((overloadable)) { (void)f; return 0.0; }

typedef int ov_a10[10];
typedef int ov_m23[2][3];
static inline int ov_arrq(const int (*p)[10]) __attribute__((overloadable)) { (void)p; return 1; }
static inline double ov_arrq(const void *p) __attribute__((overloadable)) { (void)p; return 0.0; }
static inline int ov_arrq2(const int (*p)[2][3]) __attribute__((overloadable)) { (void)p; return 1; }
static inline double ov_arrq2(const void *p) __attribute__((overloadable)) { (void)p; return 0.0; }

/* 11. (void *)0 vs (const void *, int *), C23 fixed enum, deep multilevel ptr */
static inline int ov_null_cv(const void *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double ov_null_cv(int *p) __attribute__((overloadable)) { (void)p; return 0.0; }

enum ov_fix_e : unsigned char { OV_FE0 = 0 };
static inline int ov_fix1(unsigned char x) __attribute__((overloadable)) { return x; }
static inline double ov_fix1(int x) __attribute__((overloadable)) { return (double)x; }
static inline int ov_fix2(int x) __attribute__((overloadable)) { return x; }
static inline double ov_fix2(long x) __attribute__((overloadable)) { return (double)x; }

typedef const int * const dpc1; typedef dpc1 * const dpc2; typedef dpc2 * const dpc3;
typedef dpc3 * const dpc4; typedef dpc4 * const dpc5; typedef dpc5 * const dpc6;
typedef dpc6 * const dpc7; typedef dpc7 * const dpc8; typedef dpc8 * const dpc9;
typedef dpc9 * const dpc10; typedef dpc10 * const dpc11; typedef dpc11 * const dpc12;
typedef dpc12 * const dpc13; typedef dpc13 * const dpc14; typedef dpc14 * const dpc15;
typedef dpc15 * const dpc16;
typedef const volatile int * const dpv1; typedef dpv1 * const dpv2; typedef dpv2 * const dpv3;
typedef dpv3 * const dpv4; typedef dpv4 * const dpv5; typedef dpv5 * const dpv6;
typedef dpv6 * const dpv7; typedef dpv7 * const dpv8; typedef dpv8 * const dpv9;
typedef dpv9 * const dpv10; typedef dpv10 * const dpv11; typedef dpv11 * const dpv12;
typedef dpv12 * const dpv13; typedef dpv13 * const dpv14; typedef dpv14 * const dpv15;
typedef dpv15 * const dpv16;
static inline int ov_deep17(dpc16 *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double ov_deep17(dpv16 *p) __attribute__((overloadable)) { (void)p; return 0.0; }

/* 12. Overloaded function name passed to overloaded callee & unique plain cast */
static int ov_cb(int x) __attribute__((overloadable)) { return x; }
static double ov_cb(double x) __attribute__((overloadable)) { return x; }
static inline int take_cb(int (*f)(int)) __attribute__((overloadable)) { return f(1); }
static inline double take_cb(int x) __attribute__((overloadable)) { return (double)x; }

static int *ov_tp_ptr;
extern void ov_pos_typeof_ok(typeof(ov_tp_ptr) p __attribute__((pass_object_size(0))));
extern void ov_pos_fn_param(int f(int) __attribute__((pass_object_size(0))));

/* 13. Valid pass_object_size / auto / typeof / &fn / string literal ranking */
extern int pos_only_ok(const void * __attribute__((pass_object_size(0))) p);
extern int pos_one_ov_ok(const void * __attribute__((pass_object_size(0))) p) __attribute__((overloadable));
extern int pos_ov_ok(const void *p);
extern double pos_ov_ok(const void * __attribute__((pass_object_size(0))) p) __attribute__((overloadable));
extern int ov_p_ok(const void *p) __attribute__((overloadable));
extern double ov_p_ok(const char * __attribute__((pass_object_size(0))) p) __attribute__((overloadable));

static inline int str_void(void *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double str_void(const void *p) __attribute__((overloadable)) { (void)p; return 0.0; }
static inline int str_char_vs_void(char *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double str_char_vs_void(void *p) __attribute__((overloadable)) { (void)p; return 0.0; }
static inline int str_cchar_vs_void(const char *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double str_cchar_vs_void(void *p) __attribute__((overloadable)) { (void)p; return 0.0; }
static inline int str_cchar_vs_cv(const char *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double str_cchar_vs_cv(const volatile char *p) __attribute__((overloadable)) { (void)p; return 0.0; }
static inline int u8_str_ov(unsigned char *p) __attribute__((overloadable)) { (void)p; return 1; }
static inline double u8_str_ov(const unsigned char *p) __attribute__((overloadable)) { (void)p; return 0.0; }

static void test_pass3_overloads(const char *s)
{
	auto a1 = pos_ov_ok;
	auto a2 = &pos_ov_ok;
	__typeof__(pos_only_ok) *t1;
	__typeof__(pos_one_ov_ok) *t2;
	__typeof__(pos_ov_ok) *t3;

	(void)t1;
	(void)t2;
	(void)t3;
	_Static_assert(__builtin_types_compatible_p(__typeof__(a1), int (*)(const void *)), "auto pos_ov");
	_Static_assert(__builtin_types_compatible_p(__typeof__(a2), int (*)(const void *)), "auto &pos_ov");
	(void)sizeof(pos_only_ok);
	(void)sizeof(pos_one_ov_ok);
	(void)sizeof(pos_ov_ok);
	_Static_assert(__builtin_types_compatible_p(__typeof__(t3), int (*)(const void *)), "typeof pos_ov");
	_Static_assert(__builtin_types_compatible_p(__typeof__(pos_ov_ok((void *)0)), double), "direct pos_ov");
	_Static_assert(__builtin_types_compatible_p(__typeof__((&pos_ov_ok)((void *)0)), int), "&pos_ov");
	_Static_assert(__builtin_types_compatible_p(__typeof__((*pos_ov_ok)((void *)0)), int), "*pos_ov");
	_Static_assert(__builtin_types_compatible_p(__typeof__((*&pos_ov_ok)((void *)0)), int), "*&pos_ov");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_p_ok(s)), double), "ov_p direct");
	_Static_assert(__builtin_types_compatible_p(__typeof__((&ov_p_ok)(s)), int), "&ov_p plain");
	(void)(pos_ov_ok, 0);
	_Static_assert(__builtin_types_compatible_p(__typeof__(str_void("abc")), int), "str void*");
	_Static_assert(__builtin_types_compatible_p(__typeof__(str_char_vs_void("abc")), int), "str char* vs void*");
	_Static_assert(__builtin_types_compatible_p(__typeof__(str_cchar_vs_void("abc")), int), "str cchar* vs void*");
	_Static_assert(__builtin_types_compatible_p(__typeof__(str_cchar_vs_cv("abc")), int), "str cchar* vs cv");
	_Static_assert(__builtin_types_compatible_p(__typeof__(u8_str_ov(u8"abc")), int), "u8 uchar*");
}

static void test_pass2_overloads(const int (*cfp)(void), int (*fp)(void),
				 const ov_a10 *ca, const ov_m23 *cm, void *vp,
				 enum ov_fix_e fe, dpc15 **d17)
{
	int (*ap1)(_Atomic int) = ov_atomic_top;
	double (*ap2)(int) = ov_atomic_top;
	void *mc_vp = (void *)my_memcmp;

	(void)ap1;
	(void)ap2;
	(void)mc_vp;
	ov_pos_typeof_ok(ov_tp_ptr);
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_afp(ov_af1)), int), "atomic fn");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_afp(ov_af2)), double), "non-atomic fn");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_retq(cfp)), int), "retq const");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_retq(fp)), double), "retq plain");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_arrq(ca)), int), "const A10*");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_arrq2(cm)), int), "const M23*");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_null_cv((void *)0)), double), "NULL->int*");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_null_cv(vp)), int), "vp->const void*");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_fix1(fe)), int), "fixed enum uchar");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_fix2(fe)), int), "fixed enum int");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_deep17(d17)), int), "deep17");
	_Static_assert(__builtin_types_compatible_p(__typeof__(take_cb(ov_cb)), int), "cb");
	_Static_assert(__builtin_types_compatible_p(__typeof__(take_cb(&ov_cb)), int), "&cb");
}

/*
 * check-name: overloadable
 * check-command: sparse -std=c23 -Wthread-safety -fexperimental-late-parse-attributes $file
 *
 * check-error-start
overloadable.c:43:10: warning: writing variable 'b' requires holding mutex '&obj::mlock' exclusively
 * check-error-end
 */
