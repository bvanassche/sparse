/*
 * Probing the size of an array type in an unevaluated context must not
 * modify the initializer of the symbols referenced by the array size.
 */
int static_assert_alignof_vla(void)
{
	enum e : unsigned char;
	struct box { char pad; enum e e; };
	const auto sz = __builtin_object_size(
		&((struct box){ .pad = 1, .e = (enum e)2 }), 0);
	_Static_assert(_Alignof(int[sz]) == _Alignof(int), "align");
	enum e : unsigned char { E = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box) == 16 && sizeof(struct box) == 32,
		       "align_ok");
	return (int)sz;
}

int static_assert_sizeof_vla(void)
{
	enum e : unsigned char;
	struct box { char pad; enum e e; };
	const auto sz = __builtin_object_size(
		&((struct box){ .pad = 1, .e = (enum e)2 }), 0);
	_Static_assert(sizeof(char[sz]) > 0, "sizeof");
	enum e : unsigned char { E = 1 } __attribute__((aligned(16)));
	int arr[sz];
	return sizeof(arr);
}

/*
 * check-name: reexam-probe-vla-uneval-init
 * check-command: test-linearize -std=gnu23 -Wno-decl -Wno-vla $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$32$
 * check-output-contains: ret\\.32 *\\$128$
 * check-output-excludes: ret\\.32 *\\$2$
 * check-output-excludes: ret\\.32 *\\$8$
 */
