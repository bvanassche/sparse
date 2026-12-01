#define OV __attribute__((overloadable))
#define __as1 __attribute__((address_space(1)))
#define IS(e, T) _Static_assert(_Generic((e), T: 1, default: 0), #e)

/* 1. An unmarked overload that is declared via typeof(). */
extern int real_i_fn(int);
extern __typeof__(real_i_fn) tyunm;
extern double tyunm(double) OV;
static void test_tyunm(void)
{
	IS(tyunm(1), int);
	IS(tyunm(1.0), double);
}

/* 2. A typeof() redeclaration that lacks the attribute. */
extern int redecl(int) OV;
extern __typeof__(real_i_fn) redecl;

/* 3. (void *)0 and pointers to void in another address space. */
int a1(void __as1 *p) OV;	double a1(int *p) OV;
int a2(void __as1 *p) OV;	double a2(const void *p) OV;
int a7(int __as1 *p) OV;	double a7(const void *p) OV;
int a8(void __as1 *p) OV;	double a8(void *p) OV;
static void test_null(void)
{
	IS(a1((void *)0), double);
	IS(a7((void *)0), int);
	IS(a8((void *)0), double);
	(void)a2((void *)0);
	(void)a1(0);
}

/*
 * check-name: overloadable typeof declarations and null pointer ranking
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
overloadable-typeof-null.c:17:30: error: redeclaration of 'redecl' must have the 'overloadable' attribute
overloadable-typeof-null.c:29:17: error: call to 'a2' is ambiguous
overloadable-typeof-null.c:21:40: candidate function
overloadable-typeof-null.c:21:5: candidate function
overloadable-typeof-null.c:30:17: error: call to 'a1' is ambiguous
overloadable-typeof-null.c:20:40: candidate function
overloadable-typeof-null.c:20:5: candidate function
 * check-error-end
 */
