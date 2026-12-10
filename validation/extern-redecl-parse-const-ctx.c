/*
 * Parse-time-evaluated constant expressions and types (_Static_assert,
 * aligned, _Alignas, bitfield width, enumerator initializer, _BitInt width,
 * and C23 fixed-enum underlying type) must not pollute context_dependent_exprs
 * and suppress real redeclaration conflicts.
 */
void f_conflicts(void)
{
	struct S {
		_Static_assert(sizeof(({ 1; })) == sizeof(int), "ok");
		int x;
	};
	extern struct S s;
	extern int s;

	extern int __attribute__((aligned(sizeof(({ 1; }))))) a;
	extern long a;

	extern _Alignas(sizeof(({ 1; }))) int al1;
	extern long al1;

	extern _Alignas(typeof(({ 1; }))) int al2;
	extern long al2;

	struct S_bf {
		int x : sizeof(({ 1; }));
	};
	extern struct S_bf sb;
	extern int sb;

	enum E { E0 = sizeof(({ 1; })) };
	extern enum E e;
	extern float e;

	extern _BitInt(sizeof(({ 1; })) * 8) bi;
	extern float bi;

	extern enum E_fix : typeof(({ 1; })) { EF0 = 1 } ef;
	extern float ef;

	(void)&s;
	(void)&a;
	(void)&al1;
	(void)&al2;
	(void)&sb;
	(void)&e;
	(void)&bi;
	(void)&ef;
}

static inline void f_va_parse_time(int n, ...)
{
	__builtin_va_list ap;
	struct S_va {
		_Static_assert(sizeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 1; })) == sizeof(int), "ok");
		int x : sizeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 1; }));
	};
	enum E_va {
		EV0 = sizeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 1; }))
	};
	extern struct S_va sva;
	extern struct S_va sva;
	extern enum E_va eva;
	extern enum E_va eva;
	extern int __attribute__((aligned(sizeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 1; }))))) ava;
	extern int ava;
	extern _Alignas(sizeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 1; }))) int alva;
	extern int alva;
	extern _BitInt(sizeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 1; })) * 8) biva;
	extern _BitInt(sizeof(int) * 8) biva;

	(void)&sva;
	(void)&eva;
	(void)&ava;
	(void)&alva;
	(void)&biva;
}

/*
 * check-name: extern-redecl-parse-const-ctx
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
extern-redecl-parse-const-ctx.c:14:20: error: symbol 's' redeclared with different type (different base types):
extern-redecl-parse-const-ctx.c:14:20:    int extern [addressable] s
extern-redecl-parse-const-ctx.c:13:25: note: previously declared as:
extern-redecl-parse-const-ctx.c:13:25:    struct S extern s
extern-redecl-parse-const-ctx.c:17:21: error: symbol 'a' redeclared with different type (different type sizes):
extern-redecl-parse-const-ctx.c:17:21:    long extern [addressable] [aligned] a
extern-redecl-parse-const-ctx.c:16:63: note: previously declared as:
extern-redecl-parse-const-ctx.c:16:63:    int extern [aligned] a
extern-redecl-parse-const-ctx.c:20:21: error: symbol 'al1' redeclared with different type (different type sizes):
extern-redecl-parse-const-ctx.c:20:21:    long extern [addressable] [aligned] al1
extern-redecl-parse-const-ctx.c:19:47: note: previously declared as:
extern-redecl-parse-const-ctx.c:19:47:    int extern [aligned] al1
extern-redecl-parse-const-ctx.c:23:21: error: symbol 'al2' redeclared with different type (different type sizes):
extern-redecl-parse-const-ctx.c:23:21:    long extern [addressable] [aligned] al2
extern-redecl-parse-const-ctx.c:22:47: note: previously declared as:
extern-redecl-parse-const-ctx.c:22:47:    int extern [aligned] al2
extern-redecl-parse-const-ctx.c:29:20: error: symbol 'sb' redeclared with different type (different base types):
extern-redecl-parse-const-ctx.c:29:20:    int extern [addressable] sb
extern-redecl-parse-const-ctx.c:28:28: note: previously declared as:
extern-redecl-parse-const-ctx.c:28:28:    struct S_bf extern sb
extern-redecl-parse-const-ctx.c:33:22: error: symbol 'e' redeclared with different type (different base types):
extern-redecl-parse-const-ctx.c:33:22:    float extern [addressable] e
extern-redecl-parse-const-ctx.c:32:23: note: previously declared as:
extern-redecl-parse-const-ctx.c:32:23:    unsigned int enum E extern e
extern-redecl-parse-const-ctx.c:36:22: error: symbol 'bi' redeclared with different type (different base types):
extern-redecl-parse-const-ctx.c:36:22:    float extern [addressable] bi
extern-redecl-parse-const-ctx.c:35:46: note: previously declared as:
extern-redecl-parse-const-ctx.c:35:46:    _BitInt(32)extern bi
extern-redecl-parse-const-ctx.c:39:22: error: symbol 'ef' redeclared with different type (different base types):
extern-redecl-parse-const-ctx.c:39:22:    float extern [addressable] ef
extern-redecl-parse-const-ctx.c:38:58: note: previously declared as:
extern-redecl-parse-const-ctx.c:38:58:    int enum E_fix extern ef
 * check-error-end
 */
