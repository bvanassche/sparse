/*
 * Passing a bitwise _Bool (or C23 bitwise enum : _Bool) argument to a
 * _Bool __attribute__((force)) parameter must not recurse infinitely between
 * force_cast_to() and cast_to_bool().
 */
typedef _Bool __attribute__((bitwise)) bw_bool;
typedef enum E : _Bool { E0 = 0, E1 = 1 } eb;
typedef eb __attribute__((bitwise)) bw_eb;

void lock(void) __attribute__((context(0, 1)));
void unlock(void) __attribute__((context(1, 0)));

extern void ext_bool(_Bool __attribute__((force)) b);

static inline _Bool inl_bool(_Bool __attribute__((force)) b)
{
	return b;
}
static inline _Bool inl_bool(_Bool __attribute__((force)) b);

void test_bw_bool(bw_bool x, bw_eb e)
{
	ext_bool(x);
	ext_bool(e);

	lock();
	if (inl_bool((__attribute__((force)) bw_bool)1))
		unlock();

	if (inl_bool(x) && inl_bool(e)) {
		lock();
		unlock();
	}
}

/*
 * check-name: extern-redecl-force-arg-bw-bool
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
