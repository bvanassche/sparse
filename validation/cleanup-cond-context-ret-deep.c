#define __cleanup(f) __attribute__((cleanup(f)))
#define D(p) void *b_##p __cleanup(free_inline) = a;
#define R4(p) D(p##0) D(p##1) D(p##2) D(p##3)
#define R16(p) R4(p##0) R4(p##1) R4(p##2) R4(p##3)
#define R64(p) R16(p##0) R16(p##1) R16(p##2) R16(p##3)
#define R640 R64(a) R64(b) R64(c) R64(d) R64(e) \
	     R64(f) R64(g) R64(h) R64(i) R64(j)

extern int new_trylock(void) __attribute__((context(0, -1)));
static void free_ptr(void **p) { (void)p; }

static inline void free_inline(void **p)
{
	if (*p)
		free_ptr(p);
}

static int good_deep_shared_cleanup(int c, void *a)
	__attribute__((context(0, -1)))
{
	int r = 0;

	R640
	if (c)
		r = new_trylock() ? 1 : 0;
	return r;
}

static int bad_deep_shared_cleanup(int c, void *a)
	__attribute__((context(0, -1)))
{
	int r = 0;

	R640
	if (c)
		r = !new_trylock() ? 1 : 0;
	return r;
}

/*
 * check-name: cleanup-cond-context-ret-deep
 * check-command: sparse -Wcontext -Wno-decl $file
 *
 * check-error-start
cleanup-cond-context-ret-deep.c:36:33: warning: context imbalance in 'bad_deep_shared_cleanup' - wrong count at exit
 * check-error-end
 */
