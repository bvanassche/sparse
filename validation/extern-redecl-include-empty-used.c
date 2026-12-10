/*
 * A translation unit with no top-level non-inline definitions (so
 * translation_unit_used_list starts NULL) must still replay re-accessed
 * preamble inline symbols and return any newly accessed TU-local inline
 * helpers from sparse() for expansion, linearization, and context checking.
 * A file-scope statement-expression loop before the inline definitions must
 * not trigger premature replay via evaluate_iterator(NULL).
 */
enum { X = (int)sizeof(&ext_fn) };
_Static_assert(sizeof(&pre_h) > 0, "h");
enum { L = (int)sizeof(({ for (; 0; ) ; 1; })) };

static inline int tu_bad1(int x)
{
	int *p = 1;
	__context__(1);
	return (int)(long)p + (x << 40);
}

extern inline int ext_fn(void)
{
	int *q = 1;
	int (*fp)(int) = tu_bad1;
	return (int)(long)q + fp(1);
}

static inline int tu_bad2(void)
{
	int *p = 2;
	__context__(1);
	return (int)(long)p;
}

inline int indirect_fn(void)
{
	int *q = 2;
	int (*fp)(void) = tu_bad2;
	return (int)(long)q + fp();
}

/*
 * check-name: extern-redecl-include-empty-used
 * check-command: sparse -m64 -std=gnu11 -Wno-decl -include ./extern-redecl-include-empty-used.inc $file
 *
 * check-error-start
extern-redecl-include-empty-used.c:22:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-empty-used.c:22:18:    expected int *q
extern-redecl-include-empty-used.c:22:18:    got int
extern-redecl-include-empty-used.c:36:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-empty-used.c:36:18:    expected int *q
extern-redecl-include-empty-used.c:36:18:    got int
extern-redecl-include-empty-used.c:15:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-empty-used.c:15:18:    expected int *p
extern-redecl-include-empty-used.c:15:18:    got int
extern-redecl-include-empty-used.c:29:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-empty-used.c:29:18:    expected int *p
extern-redecl-include-empty-used.c:29:18:    got int
extern-redecl-include-empty-used.c:17:37: warning: shift too big (40) for type int
extern-redecl-include-empty-used.c:13:19: warning: context imbalance in 'tu_bad1' - wrong count at exit
extern-redecl-include-empty-used.c:27:19: warning: context imbalance in 'tu_bad2' - wrong count at exit
 * check-error-end
 */
