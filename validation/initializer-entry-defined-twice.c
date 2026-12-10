/* Tests for the "Initializer entry defined twice" warning. */

/* Initializing a struct field twice should trigger the warning. */
struct normal {
	int field1;
	int field2;
};

static struct normal struct_error = {
	.field1 = 0,
	.field1 = 0
};

/* Initializing two different fields of a union should trigger the warning. */
struct has_union {
	int x;
	union {
		int a;
		int b;
	} y;
	int z;
};

static struct has_union union_error = {
	.y = {
		.a = 0,
		.b = 0
	}
};

/* Empty structures can make two fields have the same offset in a struct.
 * Initializing both should not trigger the warning. */
struct empty { };

struct same_offset {
	struct empty field1;
	int field2;
};

static struct same_offset not_an_error = {
	.field1 = { },
	.field2 = 0
};

/*
 * _Bools generally take a whole byte, so ensure that we can initialize
 * them without spewing a warning.
 */
static _Bool boolarray[3] = {
	[0] = 1,
	[1] = 1,
};

/*
 * Range initializers for _Bool arrays use byte-padded element strides:
 * whole-range overrides are suppressed and partial range overrides warn.
 */
static _Bool boolarray_whole[4] = {
	[0 ... 3] = 1,
	[2] = 0,
};

static _Bool boolarray_overlap[4] = {
	[2] = 0,
	[1 ... 2] = 1,
};

/*
 * A nested initializer that does not initialize the first member of the
 * nested aggregate must not be reported as overlapping with the member
 * that follows that aggregate.
 */
struct inner {
	void *first;
	unsigned int second;
};

struct outer {
	struct inner inner;
	void *next;
};

static struct outer nested_not_an_error = {
	.inner = { .second = 0, },
	.next = (void *)0,
};

static void nested_compound_literal(struct outer *o)
{
	*o = (struct outer){
		.inner = { .second = 0, },
		.next = (void *)0,
	};
}

/* Inner diagnostics inside overridden initializers must not be lost. */
struct inner_ov_elem { int m0; };
struct inner_ov_wrap { struct inner_ov_elem m0[4]; };
static struct inner_ov_wrap inner_ov_v = {
	.m0 = { [0].m0 = 4, [0].m0 = 5 },
	.m0 = { [1].m0 = 6 },
};
struct inner_ov_pair { int a, b; };
static struct inner_ov_pair inner_ov_tbl[4] = {
	[0 ... 3] = { .a = 1, .a = 2 },
	[0 ... 3] = { .b = 3 },
};
static struct inner_ov_pair inner_ov_div0 = {
	.a = 1 / 0,
	.a = 2,
};

/*
 * An empty nested initializer or a universal zero initializer of a member
 * that is not the first member must not be reported if the enclosing
 * initializer is expanded more than once.
 */
struct ref {
	const void *ptr;
	unsigned int nargs;
	unsigned long long args[4];
};

static void empty_nested(struct ref *r, const void *p)
{
	*r = (struct ref){ .ptr = p, .nargs = 0, .args = { } };
}

static void zero_nested(struct ref *r, const void *p)
{
	*r = (struct ref){ .ptr = p, .nargs = 0, .args = { 0 } };
}

static const struct ref const_zero_nested = {
	.ptr = (void *)0, .nargs = 1, .args = { 0 },
};

static unsigned int read_const_zero_nested(void)
{
	return const_zero_nested.nargs;
}

/*
 * Flattening an empty nested initializer must not hide a later member
 * initialized at the same offset during constant lookup.
 */
static const struct same_offset const_same_offset = {
	.field1 = { },
	.field2 = 42,
};

static int const_same_offset_arr[const_same_offset.field2];

/*
 * check-name: Initializer entry defined twice
 *
 * check-error-start
initializer-entry-defined-twice.c:10:10: warning: Initializer entry defined twice
initializer-entry-defined-twice.c:11:10:   also defined here
initializer-entry-defined-twice.c:26:18: warning: Initializer entry defined twice
initializer-entry-defined-twice.c:27:18:   also defined here
initializer-entry-defined-twice.c:65:10: warning: Initializer entry defined twice
initializer-entry-defined-twice.c:64:10:   also defined here
initializer-entry-defined-twice.c:100:18: warning: Initializer entry defined twice
initializer-entry-defined-twice.c:100:30:   also defined here
initializer-entry-defined-twice.c:105:24: warning: Initializer entry defined twice
initializer-entry-defined-twice.c:105:32:   also defined here
initializer-entry-defined-twice.c:109:10: warning: Initializer entry defined twice
initializer-entry-defined-twice.c:110:10:   also defined here
initializer-entry-defined-twice.c:109:16: warning: division by zero
 * check-error-end
 */
