/*
 * Mode-2 conservative inline expansion for __builtin_object_size() arg1 must
 * not flip __builtin_constant_p(zero()), __builtin_constant_p(0 + zero()),
 * __builtin_safe_p(zero()), __builtin_safe_p(0 + zero()), or nested
 * __builtin_object_size(buf + zero(), 0), and nested readonly probes inside
 * _Generic must restore suppressed_errors cleanly.
 */
enum e : unsigned char;
enum e_frz : unsigned char;
enum e_frz2 : unsigned char;

struct box {
	int pad;
	enum e e;
};

struct box_frz {
	int pad;
	enum e_frz e;
};

struct box_frz2 {
	int pad;
	enum e_frz2 e;
};

static inline int zero(void)
{
	return 0;
}

int no_def(void);
char bos_buf[8];

unsigned long test_bos_constp_and_safe(void)
{
	auto a = __builtin_object_size(
		&((struct box){ .pad = 1, .e = (enum e)2 }),
		__builtin_constant_p(zero()));
	auto b = __builtin_object_size(
		&((struct box){ .pad = 1, .e = (enum e)2 }),
		__builtin_safe_p(zero()));
	auto c = __builtin_object_size(
		&((struct box){ .pad = 1, .e = (enum e)2 }),
		__builtin_constant_p(0 + zero()));
	auto d = __builtin_object_size(
		&((struct box){ .pad = 1, .e = (enum e)2 }),
		__builtin_safe_p(0 + zero()));
	auto f = __builtin_object_size(
		&((struct box){ .pad = 1, .e = (enum e)2 }),
		__builtin_object_size(bos_buf + zero(), 0) == 8);
	_Static_assert(sizeof(a) + sizeof(b) + sizeof(c) + sizeof(d) +
		       sizeof(f) > 0, "uneval sizes");

	auto g = __builtin_object_size(
		&((struct box_frz){ .pad = 1, .e = (enum e_frz)2 }),
		1 - __builtin_constant_p(0 + zero()));
	auto h = __builtin_object_size(
		&((struct box_frz){ .pad = 1, .e = (enum e_frz)2 }),
		1 - __builtin_safe_p(0 + zero()));
	auto k = __builtin_object_size(
		&((struct box_frz){ .pad = 1, .e = (enum e_frz)2 }),
		1 - (__builtin_object_size(bos_buf + zero(), 0) == 8));
	auto m = __builtin_object_size(
		&((struct box_frz2){ .pad = 1, .e = (enum e_frz2)2 }),
		1 - (__builtin_object_size(bos_buf, zero()) == 8));
	_Static_assert(sizeof(g) + sizeof(h) + sizeof(k) + sizeof(m) > 0,
		       "eval sizes");

	return a + b + c + d + f + g + h + k + m;
}

int test_nested_bos_in_generic(char *buf)
{
	return _Generic((char(*)[__builtin_object_size(buf, no_def()) + 1])0,
			char(*)[1]: 1,
			default: 2);
}

enum e : unsigned char { E0 = 1 } __attribute__((aligned(16)));
enum e_frz : unsigned char { EF0 = 1 } __attribute__((aligned(16)));
enum e_frz2 : unsigned char { EF2 = 1 } __attribute__((aligned(16)));

_Static_assert(sizeof(struct box) == 32, "must not freeze");
_Static_assert(sizeof(struct box_frz) == 8, "must freeze");
_Static_assert(sizeof(struct box_frz2) == 8, "must freeze arg1 zero()");

/*
 * check-name: bos-inline-arg1-constp-and-nested
 * check-command: sparse -std=gnu23 -Wno-vla -Wno-decl $file
 */
