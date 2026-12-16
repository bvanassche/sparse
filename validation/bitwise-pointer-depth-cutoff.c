typedef unsigned int __attribute__((bitwise)) be32;

typedef void (*leaf_a)(int);
typedef void (*leaf_b)(be32);

#define WRAP1(p, n) typedef void (*f##n##_a)(p##_a); typedef void (*f##n##_b)(p##_b);
typedef leaf_a f0_a; typedef leaf_b f0_b;
WRAP1(f0, 1)   WRAP1(f1, 2)   WRAP1(f2, 3)   WRAP1(f3, 4)   WRAP1(f4, 5)
WRAP1(f5, 6)   WRAP1(f6, 7)   WRAP1(f7, 8)   WRAP1(f8, 9)   WRAP1(f9, 10)
WRAP1(f10, 11) WRAP1(f11, 12) WRAP1(f12, 13) WRAP1(f13, 14) WRAP1(f14, 15)
WRAP1(f15, 16) WRAP1(f16, 17) WRAP1(f17, 18) WRAP1(f18, 19) WRAP1(f19, 20)
WRAP1(f20, 21) WRAP1(f21, 22) WRAP1(f22, 23) WRAP1(f23, 24) WRAP1(f24, 25)
WRAP1(f25, 26) WRAP1(f26, 27) WRAP1(f27, 28) WRAP1(f28, 29) WRAP1(f29, 30)
WRAP1(f30, 31) WRAP1(f31, 32) WRAP1(f32, 33) WRAP1(f33, 34) WRAP1(f34, 35)
WRAP1(f35, 36) WRAP1(f36, 37) WRAP1(f37, 38) WRAP1(f38, 39) WRAP1(f39, 40)
WRAP1(f40, 41) WRAP1(f41, 42) WRAP1(f42, 43) WRAP1(f43, 44) WRAP1(f44, 45)
WRAP1(f45, 46) WRAP1(f46, 47) WRAP1(f47, 48) WRAP1(f48, 49) WRAP1(f49, 50)
WRAP1(f50, 51) WRAP1(f51, 52) WRAP1(f52, 53) WRAP1(f53, 54) WRAP1(f54, 55)
WRAP1(f55, 56) WRAP1(f56, 57) WRAP1(f57, 58) WRAP1(f58, 59) WRAP1(f59, 60)
WRAP1(f60, 61) WRAP1(f61, 62) WRAP1(f62, 63)

typedef void (*outer_a)(f63_a, leaf_a);
typedef void (*outer_b)(f63_b, leaf_b);

typedef leaf_b **********p10;
typedef p10 **********p20;
typedef p20 **********p30;
typedef p30 **********p40;
typedef p40 **********p50;
typedef p50 **********p60;
typedef p60 **p62;

typedef void (*fn_a)(void **, void **);
typedef void (*fn_b62)(p62 *, leaf_b *);

void test_cutoff(outer_a a, fn_a fa)
{
	(void)(outer_b)a;
	(void)(fn_b62)fa;
}

/*
 * check-name: bitwise-pointer-depth-cutoff
 * check-command: sparse -std=gnu23 -Wbitwise -Wbitwise-pointer -Wno-decl $file
 *
 * check-error-start
bitwise-pointer-depth-cutoff.c:38:16: warning: cast to void ( *[usertype]  )( ... )
bitwise-pointer-depth-cutoff.c:39:16: warning: cast to void ( *[usertype]  )( ... )
 * check-error-end
 */
