/*
 * In mode-2 conservative constant folding, __builtin_object_size() must not
 * fold an unresolved offset expression to ~0ULL/0 when folding was blocked on
 * a local variable, so an outer __builtin_object_size() arg1 == 1 still
 * evaluates arg0 and freezes struct box.
 */
enum e : unsigned char;
struct box {
	int pad;
	enum e e;
};

unsigned long f_mode2_freeze(void)
{
	char buf[8];
	int off = 0;
	auto sz = __builtin_object_size(
		&((struct box){ .pad = 1, .e = (enum e)2 }),
		__builtin_object_size(buf + off, 0) == 8);
	_Static_assert(sizeof(sz) > 0, "sz");
	return sz;
}

enum e : unsigned char { E0 = 1 } __attribute__((aligned(16)));
_Static_assert(sizeof(struct box) == 8, "must freeze because arg1 == 1");

/*
 * check-name: bos-conservative-blocked-local
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
