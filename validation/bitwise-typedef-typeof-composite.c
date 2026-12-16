typedef unsigned int __attribute__((bitwise)) be32;

void takes_int(int);

typedef void (*T_a)();
typedef typeof(T_a) T_b;
typedef typeof_unqual(T_a) T_uq;
typedef void (*const T_c)();
typedef typeof(T_c) T_cq;
typedef typeof(const T_a) T_ca;
typedef void T_bare();
typedef typeof(T_bare) *T_bp;

typedef void (*T_a)(be32);
typedef void (*const T_c)(be32);
typedef void T_bare(be32);

typedef void (*T_conflict)();
typedef typeof(T_conflict) T_conflict_b;
typedef void (*T_conflict_b)(int);
typedef void (*T_conflict)(be32);

void test_typeof_composite(void)
{
	T_b x1 = takes_int;
	T_uq x2 = takes_int;
	T_cq x3 = takes_int;
	T_ca x4 = takes_int;
	T_bp x5 = takes_int;

	(void)x1;
	(void)x2;
	(void)x3;
	(void)x4;
	(void)x5;
}

/*
 * check-name: bitwise-typedef-typeof-composite
 * check-command: sparse -std=gnu17 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-typedef-typeof-composite.c:25:18: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-typedef-typeof-composite.c:25:18:    expected void ( *[usertype] x1 )( ... )
bitwise-typedef-typeof-composite.c:25:18:    got void ( * )( ... )
bitwise-typedef-typeof-composite.c:26:19: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-typedef-typeof-composite.c:26:19:    expected void ( *[usertype] x2 )( ... )
bitwise-typedef-typeof-composite.c:26:19:    got void ( * )( ... )
bitwise-typedef-typeof-composite.c:27:19: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-typedef-typeof-composite.c:27:19:    expected void ( *const [usertype] x3 )( ... )
bitwise-typedef-typeof-composite.c:27:19:    got void ( * )( ... )
bitwise-typedef-typeof-composite.c:28:19: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-typedef-typeof-composite.c:28:19:    expected void ( *const [usertype] x4 )( ... )
bitwise-typedef-typeof-composite.c:28:19:    got void ( * )( ... )
bitwise-typedef-typeof-composite.c:29:19: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-typedef-typeof-composite.c:29:19:    expected void ( *[usertype] x5 )( ... )
bitwise-typedef-typeof-composite.c:29:19:    got void ( * )( ... )
bitwise-typedef-typeof-composite.c:20:14: error: symbol 'T_conflict_b' redeclared with different type (incompatible argument 1 (different base types)):
bitwise-typedef-typeof-composite.c:20:14:    void ( *[usertype] T_conflict_b )( ... )
bitwise-typedef-typeof-composite.c:19:28: note: previously declared as:
bitwise-typedef-typeof-composite.c:19:28:    void ( *[usertype] T_conflict_b )( ... )
 * check-error-end
 */
