enum e : unsigned char;
struct box {
	int pad;
	enum e e;
};

void *ptr_fn(void);

unsigned long test_probe_truth(void)
{
	int y = 1;
	auto sz = __builtin_object_size(
		y ? (void *)&((struct box){ .pad = 1, .e = (enum e)2 }) :
		    (void *)ptr_fn(), 0);
	_Static_assert(sizeof(sz) > 0, "");

	y = 0;
	return sz;
}

unsigned long test_bos_arg1(void)
{
	int y = 0;
	auto sz = __builtin_object_size(
		&((struct box){ .pad = 1, .e = (enum e)2 }), y);
	_Static_assert(sizeof(sz) > 0, "");

	y = 1;
	return sz;
}

enum e : unsigned char { E0 = 1 } __attribute__((aligned(16)));
_Static_assert(sizeof(struct box) == 8, "mutable local must not skip freeze");

/*
 * check-name: bos-mutable-local-probe
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
