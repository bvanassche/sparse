/*
 * Calling an inline or prototype function with a decayed array parameter
 * inside a dead if (0) branch before tag completion must not emit a stale
 * VLA warning once tag completion makes the bound a constant expression.
 */
extern int dyn_n;
enum e_v : unsigned char;
struct box_v {
	char pad;
	enum e_v e;
};

static inline int fn_inl(int a[sizeof(struct box_v) == 32 ? 1 : dyn_n])
{
	return a != (int *)0;
}

void fn_proto(int a[sizeof(struct box_v) == 32 ? 1 : dyn_n]);
void fn_still_vla(int a[sizeof(struct box_v) == 99 ? 1 : dyn_n]);

static inline int caller_dead(void)
{
	if (0) {
		fn_proto((int *)0);
		fn_still_vla((int *)0);
		return fn_inl((int *)0);
	}
	return 0;
}

enum { P = __builtin_constant_p(caller_dead()) };

enum e_v : unsigned char { EV = 1 } __attribute__((aligned(16)));

int live_use(void)
{
	fn_proto((int *)0);
	fn_still_vla((int *)0);
	return fn_inl((int *)0);
}

/*
 * check-name: dead-if-decayed-vla-reexam
 * check-command: sparse -m64 -std=gnu23 -Wvla -Wno-decl $file
 *
 * check-error-start
dead-if-decayed-vla-reexam.c:19:58: warning: Variable length array is used.
 * check-error-end
 */
