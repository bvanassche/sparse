/*
 * Preamble types and constexpr symbols examined or evaluated at parse time
 * during sparse_initial() (e.g., via _Static_assert, enum, redeclared typedef,
 * _Alignas, bitfield width, or _BitInt) must still record accessed inline
 * functions so later TUs evaluate them and linearize their helpers.
 */
static inline int bad1(int x)
{
	int *p = 1;
	__context__(1);
	return (int)(long)p + (x << 40);
}

inline int f1(void)
{
	int *q = 1;
	int (*fp)(int) = bad1;
	return (int)(long)q + fp(1);
}

inline int f2(void)
{
	int *q = 2;
	return (int)(long)q;
}

inline int f3(void)
{
	int *q = 3;
	return (int)(long)q;
}

inline int f4(void)
{
	int *q = 4;
	return (int)(long)q;
}

inline int f5(void)
{
	int *q = 5;
	return (int)(long)q;
}

inline int f6(void)
{
	int *q = 6;
	return (int)(long)q;
}

inline int f7(void)
{
	int *q = 7;
	return (int)(long)q;
}

static inline int bad8(void)
{
	int *p = 8;
	__context__(1);
	return (int)(long)p;
}

inline int f8(void)
{
	int *q = 8;
	int (*fp)(void) = bad8;
	return (int)(long)q + fp();
}

int use_all(T3 p3)
{
	return (int)(sizeof(struct s1) + sizeof(x2) + sizeof(p3) + c4 +
		     sizeof(struct s5) + sizeof(struct s6) +
		     sizeof(struct s7) + sizeof(struct s8));
}

/*
 * check-name: extern-redecl-include-parse-replay
 * check-command: sparse -m64 -std=gnu23 -Wno-decl -include ./extern-redecl-include-parse-replay.inc $file
 *
 * check-error-start
extern-redecl-include-parse-replay.c:29:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-parse-replay.c:29:18:    expected int *q
extern-redecl-include-parse-replay.c:29:18:    got int
extern-redecl-include-parse-replay.c:16:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-parse-replay.c:16:18:    expected int *q
extern-redecl-include-parse-replay.c:16:18:    got int
extern-redecl-include-parse-replay.c:23:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-parse-replay.c:23:18:    expected int *q
extern-redecl-include-parse-replay.c:23:18:    got int
extern-redecl-include-parse-replay.c:35:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-parse-replay.c:35:18:    expected int *q
extern-redecl-include-parse-replay.c:35:18:    got int
extern-redecl-include-parse-replay.c:41:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-parse-replay.c:41:18:    expected int *q
extern-redecl-include-parse-replay.c:41:18:    got int
extern-redecl-include-parse-replay.c:47:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-parse-replay.c:47:18:    expected int *q
extern-redecl-include-parse-replay.c:47:18:    got int
extern-redecl-include-parse-replay.c:53:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-parse-replay.c:53:18:    expected int *q
extern-redecl-include-parse-replay.c:53:18:    got int
extern-redecl-include-parse-replay.c:66:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-parse-replay.c:66:18:    expected int *q
extern-redecl-include-parse-replay.c:66:18:    got int
extern-redecl-include-parse-replay.c:9:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-parse-replay.c:9:18:    expected int *p
extern-redecl-include-parse-replay.c:9:18:    got int
extern-redecl-include-parse-replay.c:59:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-parse-replay.c:59:18:    expected int *p
extern-redecl-include-parse-replay.c:59:18:    got int
extern-redecl-include-parse-replay.c:11:37: warning: shift too big (40) for type int
extern-redecl-include-parse-replay.c:7:19: warning: context imbalance in 'bad1' - wrong count at exit
extern-redecl-include-parse-replay.c:57:19: warning: context imbalance in 'bad8' - wrong count at exit
 * check-error-end
 */
