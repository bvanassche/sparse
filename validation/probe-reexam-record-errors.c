struct AutoMem {
	__auto_type m;
	int x;
};

int probe_auto(int x)
{
	struct AutoMem *p = (void *)0;
	char buf[8];

	return __builtin_object_size((p->x && x) ? buf : buf + 1, 0);
}

struct AutoMem live_auto;

struct Big {
	char a[1ULL << 27];
};
_Static_assert(sizeof(struct Big) > 0, "big examined");

struct Huge {
	struct Big b;
	struct Big c;
	int x;
};

int probe_huge(int x)
{
	struct Huge *p = (void *)0;
	char buf[8];

	return __builtin_object_size((p->x && x) ? buf : buf + 1, 0);
}

struct Huge live_huge;

enum e1 : unsigned char;
struct S_enum {
	enum e1 a[2];
};
_Static_assert(sizeof(struct S_enum) == 2, "ok");

enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));

int probe_enum_reexam(int x)
{
	struct S_enum *p = (void *)0;
	char buf[8];

	return __builtin_object_size((p->a[0] && x) ? buf : buf + 1, 0);
}

struct S_enum live_s;

/*
 * check-name: probe-reexam-record-errors
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
probe-reexam-record-errors.c:2:21: error: member 'm' has __auto_type
probe-reexam-record-errors.c:21:8: error: struct is too large
probe-reexam-record-errors.c:39:18: error: size of array element is not a multiple of its alignment
 * check-error-end
 */
