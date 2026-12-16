/*
 * Verify expand_call() isolates conservative_const_blocked around every
 * __builtin_object_size() call, including !bos_uneval calls (odd types 1/3
 * and even types whose arg0 contains a call or statement expression), so
 * mode-2 probing does not leak blocked state and freeze struct layouts early.
 */
enum e1 : unsigned char;
struct box1 {
	int pad;
	enum e1 e;
};

unsigned long test_bos_blocked_iso(char *p, int n)
{
	char buf[16];
	char *q = buf;
	auto sz = __builtin_object_size(
		&((struct box1){ .pad = 1, .e = (enum e1)2 }),
		(__builtin_object_size(q + ({ 0; }), 0) - 16) +
		__builtin_object_size(p + n, 3));

	_Static_assert(sizeof(sz) > 0, "sz1");
	return sz;
}

enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
_Static_assert(sizeof(struct box1) == 32, "must not freeze");

/*
 * check-name: bos-non-uneval-blocked-iso
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
