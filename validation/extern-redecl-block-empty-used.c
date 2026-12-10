/*
 * When a translation unit has no top-level non-inline definitions
 * (translation_unit_used_list == NULL), re-accessing preamble inline symbols
 * (including via block-scope extern linking in the preamble or earlier-TU
 * references) must still evaluate current-TU inline definitions and return
 * newly accessed TU-local inline helpers for expansion and context checking.
 */
enum { X1 = (int)sizeof(&blk_fn) };
enum { X2 = (int)sizeof(&ext_fn) };
_Static_assert(sizeof(&pre_h) > 0, "h");
enum { L = (int)sizeof(({ for (; 0; ) ; 1; })) };

static inline int bad_blk(int x)
{
	int *p = 1;
	__context__(1);
	return (int)(long)p + (x << 40);
}

inline int blk_fn(void)
{
	int *q = 1;
	int (*fp)(int) = bad_blk;
	return (int)(long)q + fp(1);
}

static inline int bad_ext(void)
{
	int *p = 2;
	__context__(1);
	return (int)(long)p;
}

extern inline int ext_fn(void)
{
	int *q = 2;
	int (*fp)(void) = bad_ext;
	return (int)(long)q + fp();
}

static inline int bad_ind(void)
{
	int *p = 3;
	__context__(1);
	return (int)(long)p;
}

inline int ind_fn(void)
{
	int *q = 3;
	int (*fp)(void) = bad_ind;
	return (int)(long)q + fp();
}

/*
 * check-name: extern-redecl-block-empty-used
 * check-command: sparse -m64 -std=gnu11 -Wno-decl -include ./extern-redecl-block-empty-used.inc ./extern-redecl-block-empty-used-tu1.inc $file
 *
 * check-error-start
extern-redecl-block-empty-used.c:22:18: warning: incorrect type in initializer (different base types)
extern-redecl-block-empty-used.c:22:18:    expected int *q
extern-redecl-block-empty-used.c:22:18:    got int
extern-redecl-block-empty-used.c:36:18: warning: incorrect type in initializer (different base types)
extern-redecl-block-empty-used.c:36:18:    expected int *q
extern-redecl-block-empty-used.c:36:18:    got int
extern-redecl-block-empty-used.c:50:18: warning: incorrect type in initializer (different base types)
extern-redecl-block-empty-used.c:50:18:    expected int *q
extern-redecl-block-empty-used.c:50:18:    got int
extern-redecl-block-empty-used.c:15:18: warning: incorrect type in initializer (different base types)
extern-redecl-block-empty-used.c:15:18:    expected int *p
extern-redecl-block-empty-used.c:15:18:    got int
extern-redecl-block-empty-used.c:29:18: warning: incorrect type in initializer (different base types)
extern-redecl-block-empty-used.c:29:18:    expected int *p
extern-redecl-block-empty-used.c:29:18:    got int
extern-redecl-block-empty-used.c:43:18: warning: incorrect type in initializer (different base types)
extern-redecl-block-empty-used.c:43:18:    expected int *p
extern-redecl-block-empty-used.c:43:18:    got int
extern-redecl-block-empty-used.c:17:37: warning: shift too big (40) for type int
extern-redecl-block-empty-used.c:13:19: warning: context imbalance in 'bad_blk' - wrong count at exit
extern-redecl-block-empty-used.c:27:19: warning: context imbalance in 'bad_ext' - wrong count at exit
extern-redecl-block-empty-used.c:41:19: warning: context imbalance in 'bad_ind' - wrong count at exit
 * check-error-end
 */
