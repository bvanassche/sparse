#define __cleanup(f) __attribute__((cleanup(f)))

extern int trylock(void) __attribute__((context(0, -1)));
extern void *get_ptr(int idx);
static void release_ptr(void **p) { (void)p; }

static inline void cleanup_ptr(void **p)
{
	if (*p)
		release_ptr(p);
}

#define DECL16 \
	void *p0 __cleanup(cleanup_ptr) = get_ptr(0); \
	void *p1 __cleanup(cleanup_ptr) = get_ptr(1); \
	void *p2 __cleanup(cleanup_ptr) = get_ptr(2); \
	void *p3 __cleanup(cleanup_ptr) = get_ptr(3); \
	void *p4 __cleanup(cleanup_ptr) = get_ptr(4); \
	void *p5 __cleanup(cleanup_ptr) = get_ptr(5); \
	void *p6 __cleanup(cleanup_ptr) = get_ptr(6); \
	void *p7 __cleanup(cleanup_ptr) = get_ptr(7); \
	void *p8 __cleanup(cleanup_ptr) = get_ptr(8); \
	void *p9 __cleanup(cleanup_ptr) = get_ptr(9); \
	void *p10 __cleanup(cleanup_ptr) = get_ptr(10); \
	void *p11 __cleanup(cleanup_ptr) = get_ptr(11); \
	void *p12 __cleanup(cleanup_ptr) = get_ptr(12); \
	void *p13 __cleanup(cleanup_ptr) = get_ptr(13); \
	void *p14 __cleanup(cleanup_ptr) = get_ptr(14); \
	void *p15 __cleanup(cleanup_ptr) = get_ptr(15)

static int phi16_ok(int k) __attribute__((context(0, -1)))
{
	int ret;

	DECL16;
	switch (k) {
	case 0: ret = trylock(); break;
	case 1: ret = trylock(); break;
	case 2: ret = trylock(); break;
	case 3: ret = trylock(); break;
	case 4: ret = trylock(); break;
	case 5: ret = trylock(); break;
	case 6: ret = trylock(); break;
	case 7: ret = trylock(); break;
	case 8: ret = trylock(); break;
	case 9: ret = trylock(); break;
	case 10: ret = trylock(); break;
	case 11: ret = trylock(); break;
	case 12: ret = trylock(); break;
	case 13: ret = trylock(); break;
	case 14: ret = trylock(); break;
	default: ret = trylock(); break;
	}
	return ret;
}

static int phi16_bad(int k) __attribute__((context(0, -1)))
{
	int ret;

	DECL16;
	switch (k) {
	case 0: ret = trylock(); break;
	case 1: ret = trylock(); break;
	case 2: ret = trylock(); break;
	case 3: ret = trylock(); break;
	case 4: ret = trylock(); break;
	case 5: ret = trylock(); break;
	case 6: ret = trylock(); break;
	case 7: ret = trylock(); break;
	case 8: ret = trylock(); break;
	case 9: ret = trylock(); break;
	case 10: ret = trylock(); break;
	case 11: ret = trylock(); break;
	case 12: ret = trylock(); break;
	case 13: ret = trylock(); break;
	case 14: ret = !trylock(); break;
	default: ret = trylock(); break;
	}
	return ret;
}

static int tree15_ok(int c0, int c1, int c2, int c3, int c4, int c5, int c6,
		     int c7, int c8, int c9, int c10, int c11, int c12,
		     int c13, int c14) __attribute__((context(0, -1)))
{
	DECL16;
	int t = trylock();
	int b0 = c0 ? (c1 ? (c2 ? t : t) : (c3 ? t : t))
		    : (c4 ? (c5 ? t : t) : (c6 ? t : t));
	int b1 = c7 ? (c8 ? (c9 ? t : t) : (c10 ? t : t))
		    : (c11 ? (c12 ? t : t) : (c13 ? t : t));

	return c14 ? b0 : b1;
}

static int many_locks_ok(int k)
	__attribute__((context(300, 300), context(0, -1)))
{
	DECL16;
	(void)k;
	return trylock();
}

static int many_locks_bad(int k)
	__attribute__((context(300, 300), context(0, -1)))
{
	DECL16;
	(void)k;
	return !trylock();
}

/*
 * check-name: cleanup-cond-context-ret-many
 * check-command: sparse -Wcontext -Wno-decl $file
 *
 * check-error-start
cleanup-cond-context-ret-many.c:77:32: warning: context imbalance in 'phi16_bad' - wrong count at exit
cleanup-cond-context-ret-many.c:110:24: warning: context imbalance in 'many_locks_bad' - wrong count at exit
 * check-error-end
 */
