struct B1 { int bf : 3; };
struct Use {
	typeof(((struct B1 *)0)->bf) x;
};

static void test_struct_member(void)
{
	if (0) {
		struct Use u;
		(void)u;
	}
	struct Use v;
	(void)v;
}

struct B2 { int bf : 3; };
typedef typeof(((struct B2 *)0)->bf) bf_t;
struct DeadOnlyPair {
	bf_t a;
	bf_t b;
};

static void test_typedef_once(void)
{
	if (0) {
		struct DeadOnlyPair u;
		(void)u;
	}
	bf_t v;
	(void)v;
}

struct B3 { int bf : 3; };
typeof(((struct B3 *)0)->bf) bf_fn(void);

static void test_fn_ret(void)
{
	if (0)
		(void)bf_fn();
	(void)bf_fn();
}

struct B4 { int bf : 3; };
struct PtrUse {
	typeof(((struct B4 *)0)->bf) *p;
};

static void test_ptr_deref(void)
{
	if (0) {
		struct PtrUse u;
		(void)*u.p;
	}
	struct PtrUse v;
	(void)*v.p;
}

struct B_dead { int bf : 3; };
struct OnlyDead {
	typeof(((struct B_dead *)0)->bf) x;
};

static void test_never_live(void)
{
	if (0) {
		struct OnlyDead u;
		(void)u;
	}
}

/*
 * check-name: typeof-bitfield-dead-replay
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
typeof-bitfield-dead-replay.c:1:20: warning: typeof applied to bitfield type
typeof-bitfield-dead-replay.c:16:20: warning: typeof applied to bitfield type
typeof-bitfield-dead-replay.c:33:20: warning: typeof applied to bitfield type
typeof-bitfield-dead-replay.c:43:20: warning: typeof applied to bitfield type
 * check-error-end
 */
