/*
 * __builtin_object_size() with inner constant array bounds referencing
 * re-examinable tags (char[sizeof(struct box)]) must detect SYM_ARRAY's
 * array_size dependency and re-evaluate cleanly after tag completion.
 */
int test_bos_inner_arr(void)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	char buf[64];
	auto r = __builtin_object_size(buf + sizeof(char[sizeof(struct box2)]), 0);
	_Static_assert(sizeof(r) > 0, "r2");
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	_Static_assert(sizeof(struct box2) == 32, "box2");
	return (int)r;
}

int test_bos_cl_inner_arr(void)
{
	enum e3 : unsigned char;
	struct box3 { char pad; enum e3 e; };
	auto r = __builtin_object_size((char[sizeof(struct box3)]){ 0 }, 0);
	_Static_assert(sizeof(r) > 0, "r3");
	enum e3 : unsigned char { E3 = 1 } __attribute__((aligned(16)));
	_Static_assert(sizeof(struct box3) == 32, "box3");
	return (int)r;
}

enum e4 : unsigned char;
struct box4 { char pad; enum e4 e; };

static inline __SIZE_TYPE__ inl_bos_inner_arr(void)
{
	char buf[64];
	auto r = __builtin_object_size(buf + sizeof(char[sizeof(struct box4)]), 0);
	_Static_assert(sizeof(r) > 0, "r4");
	return r;
}

enum e4 : unsigned char { E4 = 1 } __attribute__((aligned(16)));

__SIZE_TYPE__ call_inl_bos_inner_arr(void)
{
	return inl_bos_inner_arr();
}

/*
 * check-name: reexam-bos-inner-array
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(3): ret\\.[0-9]* *\\$32$
 * check-output-excludes: ret\\.[0-9]* *\\$62$
 * check-output-excludes: ret\\.[0-9]* *\\$2$
 */
