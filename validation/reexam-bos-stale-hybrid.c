/*
 * __builtin_object_size() on re-examinable aggregates (compound literals,
 * member addresses, pointer arithmetic, and unexamined globals/arrays) must
 * re-examine object sizes and re-evaluate stale member offsets / element
 * strides after a referenced C23 fixed-type enum completes with aligned(N),
 * never returning stale sizes or impossible hybrid values.
 */
enum e_glob : unsigned char;
struct box_glob { char pad; enum e_glob e; };
extern struct box_glob g_buf[10];

__SIZE_TYPE__ test_bos_cl_direct(void)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 e; };
	auto r = __builtin_object_size(&((struct box1){ .pad = 1, .e = (enum e1)2 }), 0);
	_Static_assert(sizeof(r) > 0, "r1");
	enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box1) == 16 && sizeof(struct box1) == 32, "grew1");
	return r;
}

__SIZE_TYPE__ test_bos_local_member(void)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	struct box2 v;
	auto r = __builtin_object_size(&v.e, 0);
	_Static_assert(sizeof(r) > 0, "r2");
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box2) == 16 && sizeof(struct box2) == 32, "grew2");
	return r;
}

__SIZE_TYPE__ test_bos_ptr_arith(void)
{
	enum e3 : unsigned char;
	struct box3 { char pad; enum e3 e; };
	struct box3 buf[10];
	auto r = __builtin_object_size(buf + 1, 0);
	_Static_assert(sizeof(r) > 0, "r3");
	enum e3 : unsigned char { E3 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box3) == 16 && sizeof(struct box3) == 32, "grew3");
	return r;
}

__SIZE_TYPE__ test_bos_global_arr_no_sizeof(void)
{
	auto r = __builtin_object_size(g_buf, 0);
	_Static_assert(sizeof(r) > 0, "rg");
	return r;
}

enum e_glob : unsigned char { EG = 1 } __attribute__((aligned(16)));

/*
 * check-name: reexam-bos-stale-hybrid
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.[0-9]* *\\$32$
 * check-output-contains: ret\\.[0-9]* *\\$16$
 * check-output-contains: ret\\.[0-9]* *\\$288$
 * check-output-contains: ret\\.[0-9]* *\\$320$
 * check-output-excludes: ret\\.[0-9]* *\\$2$
 * check-output-excludes: ret\\.[0-9]* *\\$20$
 * check-output-excludes: ret\\.[0-9]* *\\$31$
 * check-output-excludes: ret\\.[0-9]* *\\$318$
 */
