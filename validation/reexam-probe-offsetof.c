/*
 * clone_probe_expr_rec() must check expr->op == '[' before cloning
 * EXPR_OFFSETOF's union member expr->index, because when expr->op == '.'
 * the union stores struct ident *ident rather than struct expression *.
 */
struct probe_off_s {
	int x;
	int a;
	struct {
		char pad[4];
		int arr[8];
	} nested;
};

int test_vla_offsetof_member(int n)
{
	int arr[n + __builtin_offsetof(struct probe_off_s, a)];
	_Static_assert(_Alignof(typeof(arr)) == _Alignof(int), "align member");
	return (int)sizeof(arr);
}

int test_vla_offsetof_indexed(int n)
{
	int arr[n + __builtin_offsetof(struct probe_off_s, nested.arr[3])];
	_Static_assert(_Alignof(typeof(arr)) == _Alignof(int), "align indexed");
	return (int)sizeof(arr);
}

/* Linux kernel DEFINE_FLEX-style padding array using __builtin_offsetof(). */
struct flex_hdr {
	unsigned int tag;
	int count;
	char data[];
};

struct flex_buf {
	union {
		unsigned char __padding[__builtin_offsetof(struct flex_hdr, data) + 16];
		struct flex_hdr hdr;
	};
};

_Static_assert(sizeof(struct flex_buf) == __builtin_offsetof(struct flex_hdr, data) + 16,
	       "define_flex size");
_Static_assert(_Alignof(typeof(((struct flex_buf *)0)->__padding)) == 1,
	       "define_flex typeof");

/*
 * check-name: reexam-probe-offsetof
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-vla $file
 */
