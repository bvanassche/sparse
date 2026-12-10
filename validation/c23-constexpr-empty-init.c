/*
 * Flattening an empty nested initializer must not trigger false
 * "Initializer entry defined twice" warnings on repeated expansion or break
 * constant lookup for members at the same offset in C23 constexpr objects.
 */
struct empty { };

struct with_empty {
	struct empty e;
	int x;
};

constexpr struct with_empty ce_empty = { .e = {}, .x = 42 };
_Static_assert(ce_empty.x == 42, "ce_empty.x");

struct nonzero_empty {
	int a;
	struct empty e;
	int b;
};

constexpr struct nonzero_empty ce_nz = { .a = 1, .e = {}, .b = 2 };
_Static_assert(ce_nz.b == 2, "ce_nz.b");

struct with_zla {
	int z[0];
	int x;
};

constexpr struct with_zla ce_zla = { .z = {}, .x = 9 };
_Static_assert(ce_zla.x == 9, "ce_zla.x");

struct inner {
	int a;
	int b;
};

union u {
	struct inner in;
	int x;
};

constexpr union u cu_empty = { .in = {}, .x = 7 };
_Static_assert(cu_empty.x == 7, "cu_empty.x");

constexpr union u cu_zero = { .in = { 0 }, .x = 8 };
_Static_assert(cu_zero.x == 8, "cu_zero.x");

struct outer {
	int x;
	struct inner in;
};

constexpr struct outer ce_nonoverlap = { .x = 1, .in = {} };
_Static_assert(ce_nonoverlap.x == 1, "ce_nonoverlap.x");

constexpr struct outer ce_nonoverlap_zero = { .x = 1, .in = { 0 } };
_Static_assert(ce_nonoverlap_zero.x == 1, "ce_nonoverlap_zero.x");

/* An empty initializer that follows a member at the same offset. */
constexpr struct with_empty ce_empty_last = { .x = 42, .e = {} };
_Static_assert(ce_empty_last.x == 42, "ce_empty_last.x");

constexpr struct with_zla ce_zla_last = { .x = 9, .z = {} };
_Static_assert(ce_zla_last.x == 9, "ce_zla_last.x");

/*
 * check-name: c23-constexpr-empty-init
 * check-command: sparse -std=gnu23 $file
 */
