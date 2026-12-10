/*
 * expr_has_call_or_stmt() must conservatively return true when depth > 64 so
 * deeply nested calls inside __builtin_object_size() arg 0 are not wrongly
 * classified as unevaluated.
 */
void *take_box_ptr(void *);

#define C1(x) (0, (x))
#define C4(x) C1(C1(C1(C1(x))))
#define C16(x) C4(C4(C4(C4(x))))
#define C64(x) C16(C16(C16(C16(x))))

__SIZE_TYPE__ deep_live_call_bos(void)
{
	enum e : unsigned char;
	struct box { char pad; enum e e; };

	auto r = __builtin_object_size(
		C64(take_box_ptr(&((struct box){ .pad = 1, .e = (enum e)2 }))),
		0);
	_Static_assert(sizeof(r) > 0, "r");
	enum e : unsigned char { E = 1 } __attribute__((aligned(16)));
	_Static_assert(sizeof(struct box) == 2,
		       "deep live call must freeze struct box before enum def");
	return r;
}

/*
 * check-name: builtin-object-size-deep-call
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
