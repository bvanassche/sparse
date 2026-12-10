/*
 * Overriding a sub-object with a later initializer list or switching the
 * active member of a union in a static aggregate initializer must clear
 * stale bytes from earlier entries. Nested compound literals initializing
 * structure or union members must emit their initializer values without
 * interfering with pointers to static compound literals.
 */
struct in {
	int a, b;
};

struct out {
	int k;
	struct in s;
};

struct holder {
	struct in *p;
	struct in s;
};

union u1 {
	struct {
		unsigned int a, b;
	} p;
	struct {
		unsigned int x, y;
	} q;
};

union outer_u {
	struct {
		int a, b;
	} s;
	int z;
};

union outer_nu {
	union u1 u;
	int z;
};

struct anon_u {
	int tag;
	union {
		struct {
			int a, b;
		} p;
		struct {
			int x, y;
		} q;
	};
};

union u2 {
	struct {
		unsigned int a:4, b:4;
	} bf1;
	struct {
		unsigned int x:4, y:4;
	} bf2;
};

union u3 {
	int i;
	struct {
		unsigned int a:4, b:4;
	} bf;
};

union ubf {
	unsigned int a:8;
	unsigned int b:4;
};

struct bf_sub {
	unsigned int a:4, b:4;
};

struct outer_bf {
	int k;
	struct bf_sub s;
};

struct out g_sub = { .k = 101, .s = { 901, 902 }, .s = { .a = 102 } };
struct out g_empty = { .k = 103, .s = { 903, 904 }, .s = {} };
struct out g_sub_field = { .k = 104, .s = { 905, 105 }, .s.a = 106 };
int a2d[2][3] = { [0] = { 906, 907, 908 }, [0] = { 107 } };
int a2d_rng[3][3] = { [0 ... 1] = { 108, 109, 110 }, [1 ... 2] = { 111 } };
union u1 gu1 = { .p = { 909, 910 }, .q.x = 112 };
union u1 gu1_arr[2] = {
	[0] = { .p = { 911, 912 } },
	[1] = { .q = { 913, 113 } },
	[0 ... 1].q.x = 114,
};
union outer_u gou = { .s = { 914, 915 }, .s = { 916, 917 }, .z = 115 };
union outer_nu gonu = {
	.u = { .p = { 918, 919 } },
	.u = { .q = { 920, 921 } },
	.z = 116,
};
struct anon_u ganon = { .tag = 117, .p = { 922, 923 }, .q.x = 118 };
struct out g_cl = { 119, (struct in){ 120, 121 } };
struct out g_cl_c23 = { 122, (static constexpr struct in){ 123, 124 } };
struct out g_cl_ovr = { .k = 125, .s = { 924, 925 }, .s = (struct in){ .a = 126 } };
struct in garr[2] = { (struct in){ 127, 128 }, (struct in){ 129, 130 } };
struct holder g_ptr_cl = { &(struct in){ 131, 132 }, (struct in){ 133, 134 } };
union u2 gu2 = { .bf1 = { 3, 5 }, .bf2.x = 9 };
union u3 gu3 = { .i = 0x12345678, .bf.a = 11 };
union ubf gubf = { .a = 0x53, .b = 12 };
struct outer_bf gobf1 = { .k = 135, .s = { 3, 5 }, .s = { .a = 13 } };
struct outer_bf gobf2 = { .k = 136, .s = { 3, 5 }, .s = {} };

int f_local_static(void)
{
	static struct out ls_sub = {
		.k = 137, .s = { 926, 927 }, .s = { .a = 138 }
	};
	static struct out ls_cl = { 139, (struct in){ 140, 141 } };
	static union u2 ls_u2 = { .bf1 = { 3, 5 }, .bf2.x = 14 };

	return ls_sub.s.b + ls_cl.s.a + ls_u2.bf2.y;
}

/*
 * check-name: compile-i386-struct-override-data
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl -Wno-override-init $file
 *
 * check-output-ignore
 * check-output-excludes: unsupported
 * check-output-excludes: ^[[:space:]]*\\.long[[:space:]]*9[0-9][0-9]$
 * check-output-excludes: ^[[:space:]]*\\.long[[:space:]]*305419896$
 * check-output-excludes: ^[[:space:]]*\\.byte[[:space:]]*\\(83\\|89\\|92\\|93\\|94\\)$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*101$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*102$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*103$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*104$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*105$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*106$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*107$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*108$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*109$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*110$
 * check-output-pattern(2): ^[[:space:]]*\\.long[[:space:]]*111$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*112$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*113$
 * check-output-pattern(2): ^[[:space:]]*\\.long[[:space:]]*114$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*115$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*116$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*117$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*118$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*119$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*120$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*121$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*122$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*123$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*124$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*125$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*126$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*127$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*128$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*129$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*130$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*\\.L[0-9]*$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*131$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*132$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*133$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*134$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*9$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*11$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*12$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*135$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*13$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*136$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*137$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*138$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*139$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*140$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*141$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*14$
 */
