/*
 * Early parse-time examination via sizeof(uarr_t) calls strip_array_qualifiers()
 * on typeof_unqual of a qualified array typedef, producing a cloned SYM_ARRAY
 * with orig_array provenance. Redeclaring the array or element typedef with a
 * prototype must still propagate through orig_array to 1D/2D globals and
 * struct members.
 */
typedef void (*f_u)();
typedef void (*f_p)(int);

/* 1D array, users declared after sizeof() */
typedef const f_u arr1_t[2];
typedef typeof_unqual(arr1_t) uarr1_t;
enum { SZ1 = sizeof(uarr1_t) };
extern uarr1_t g1;
struct S1 {
	uarr1_t m;
};
typedef const f_p arr1_t[2];

static void test1(struct S1 *p)
{
	g1[0](1);
	p->m[0](1);
}

/* 2D array, users declared after sizeof() */
typedef const f_u arr2_t[2][3];
typedef typeof_unqual(arr2_t) uarr2_t;
enum { SZ2 = sizeof(uarr2_t) };
extern uarr2_t g2;
struct S2 {
	uarr2_t m;
};
typedef const f_p arr2_t[2][3];

static void test2(struct S2 *p)
{
	g2[0][0](1);
	p->m[0][0](1);
}

/* 1D array, users declared before sizeof() */
typedef const f_u arr3_t[2];
typedef typeof_unqual(arr3_t) uarr3_t;
extern uarr3_t g3;
struct S3 {
	uarr3_t m;
};
enum { SZ3 = sizeof(uarr3_t) };
typedef const f_p arr3_t[2];

static void test3(struct S3 *p)
{
	g3[0](1);
	p->m[0](1);
}

/* Redeclaring element typedef instead of array typedef */
typedef void (*fn5_t)();
typedef const fn5_t arr5_t[2];
typedef typeof_unqual(arr5_t) uarr5_t;
enum { SZ5 = sizeof(uarr5_t) };
extern uarr5_t g5;
struct S5 {
	uarr5_t m;
};
typedef void (*fn5_t)(int);

static void test5(struct S5 *p)
{
	g5[0](1);
	p->m[0](1);
}

/*
 * check-name: typeof-unqual-array-early-sizeof-proto
 * check-command: sparse -std=gnu17 -Wno-decl $file
 */
