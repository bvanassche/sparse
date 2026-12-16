/*
 * Cloned compound literals inside dead if (0) / switch (0) arms of static
 * inline functions must defer evaluation to statement evaluation rather than
 * evaluating eagerly during copy_expression() before dead-branch warning
 * suppression is active.
 */
typedef unsigned int __attribute__((bitwise)) be32;

enum e1 : unsigned char;
struct S {
	enum e1 e;
	int x;
};

static inline int f_dead_if(void)
{
	if (0) {
		auto r = (struct S){ .x = (be32)1 };
		enum { E = (int)sizeof(r) };
		return E;
	}
	return 0;
}

static inline int f_dead_switch(void)
{
	switch (0) {
	case 1: {
		auto r = (struct S){ .x = (be32)1 };
		enum { E = (int)sizeof(r) };
		return E;
	}
	default:
		return 0;
	}
}

enum e1 : unsigned char {
	E1 = 1,
} __attribute__((aligned(16)));

int c1(void)
{
	return f_dead_if() + f_dead_switch();
}

int c2(void)
{
	return f_dead_if() + f_dead_switch();
}

/*
 * check-name: inline-dead-if-cl-no-dup-warn
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
inline-dead-if-cl-no-dup-warn.c:18:44: warning: cast to restricted be32
inline-dead-if-cl-no-dup-warn.c:18:44: warning: incorrect type in initializer (different base types)
inline-dead-if-cl-no-dup-warn.c:18:44:    expected int x
inline-dead-if-cl-no-dup-warn.c:18:44:    got restricted be32 [usertype]
inline-dead-if-cl-no-dup-warn.c:29:44: warning: cast to restricted be32
inline-dead-if-cl-no-dup-warn.c:29:44: warning: incorrect type in initializer (different base types)
inline-dead-if-cl-no-dup-warn.c:29:44:    expected int x
inline-dead-if-cl-no-dup-warn.c:29:44:    got restricted be32 [usertype]
 * check-error-end
 */
