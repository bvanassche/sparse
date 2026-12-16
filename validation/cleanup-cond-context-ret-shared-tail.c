#define __cleanup(f) __attribute__((cleanup(f)))

static void free_ptr(void **p) { (void)p; }

static inline void free_inline(void **p)
{
	if (*p)
		free_ptr(p);
}

#define C5(p, q) \
	void *p##0 __cleanup(free_inline) = (q); (void)p##0; \
	void *p##1 __cleanup(free_inline) = (q); (void)p##1; \
	void *p##2 __cleanup(free_inline) = (q); (void)p##2; \
	void *p##3 __cleanup(free_inline) = (q); (void)p##3; \
	void *p##4 __cleanup(free_inline) = (q); (void)p##4

#define C25(q) C5(a, q); C5(b, q); C5(c, q); C5(d, q); C5(e, q)

static int caught_when_first(int x, void *a, void *b)
	__attribute__((context(0, -1)))
{
	void *p1 __cleanup(free_inline) = b;
	void *p2 __cleanup(free_inline) = a;

	(void)p1;
	(void)p2;
	if (x)
		__context__(1);
	else
		__context__(1);
	return a ? 0 : 1;
}

static int missed_bug(int x, void *a, void *b)
	__attribute__((context(0, -1)))
{
	void *p1 __cleanup(free_inline) = b;
	void *p2 __cleanup(free_inline) = a;

	(void)p1;
	(void)p2;
	if (x)
		__context__(1);
	else
		__context__(1);
	return a ? 1 : 0;
}

static int good_shared_tail(int x, void *a, void *b)
	__attribute__((context(0, -1)))
{
	void *p1 __cleanup(free_inline) = b;
	void *p2 __cleanup(free_inline) = a;

	(void)p1;
	(void)p2;
	if (x)
		__context__(1);
	else
		__context__(1);
	return a ? 1 : 2;
}

static int intra_tail_phi_missed(int x, void *a, void *b, void *c)
	__attribute__((context(0, -1)))
{
	C25(b);
	int ret;

	if (x)
		__context__(1);
	else
		__context__(1);
	if (a) {
		void *p2 __cleanup(free_inline) = a;
		(void)p2;
		ret = 2;
	} else if (c) {
		void *p3 __cleanup(free_inline) = c;
		(void)p3;
		ret = 0;
	} else {
		ret = 3;
	}
	return ret;
}

static int intra_tail_phi_good(int x, void *a, void *b, void *c)
	__attribute__((context(0, -1)))
{
	C25(b);
	int ret;

	if (x)
		__context__(1);
	else
		__context__(1);
	if (a) {
		void *p2 __cleanup(free_inline) = a;
		(void)p2;
		ret = 2;
	} else if (c) {
		void *p3 __cleanup(free_inline) = c;
		(void)p3;
		ret = 1;
	} else {
		ret = 3;
	}
	return ret;
}

/*
 * check-name: cleanup-cond-context-ret-shared-tail
 * check-command: sparse -Wcontext -Wno-decl $file
 *
 * check-error-start
cleanup-cond-context-ret-shared-tail.c:29:17: warning: context imbalance in 'caught_when_first' - wrong count at exit
cleanup-cond-context-ret-shared-tail.c:44:17: warning: context imbalance in 'missed_bug' - wrong count at exit
cleanup-cond-context-ret-shared-tail.c:72:17: warning: context imbalance in 'intra_tail_phi_missed' - wrong count at exit
 * check-error-end
 */
