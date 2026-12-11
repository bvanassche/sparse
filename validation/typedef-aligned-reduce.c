/*
 * __attribute__((aligned(N))) on a typedef (including typedefs of already
 * aligned typedefs and struct/array/typeof uses) can reduce alignment below
 * the underlying type's natural alignment, whereas unpacked struct/union
 * members and C11 _Alignas cannot reduce alignment.
 */
typedef long long s64;
_Static_assert(_Alignof(s64) == 8, "s64 natural alignment");

typedef s64 __attribute__((aligned(4))) compat_s64;
typedef __attribute__((aligned(4))) s64 compat_s64_pre;
typedef long long __attribute__((aligned(4))) compat_ll4;
typedef compat_s64 compat_s64_alias;
typedef compat_s64 __attribute__((aligned(2))) compat_s64_al2;
typedef compat_s64 __attribute__((aligned(16))) compat_s64_al16;

_Static_assert(_Alignof(compat_s64) == 4, "compat_s64 align 4");
_Static_assert(_Alignof(compat_s64_pre) == 4, "compat_s64_pre align 4");
_Static_assert(_Alignof(compat_ll4) == 4, "compat_ll4 align 4");
_Static_assert(_Alignof(compat_s64_alias) == 4, "compat_s64_alias align 4");
_Static_assert(_Alignof(compat_s64_al2) == 2, "compat_s64_al2 align 2");
_Static_assert(_Alignof(compat_s64_al16) == 16, "compat_s64_al16 align 16");
_Static_assert(_Alignof(typeof(compat_s64)) == 4, "typeof compat_s64 align 4");

struct compat_siginfo_like {
	int a, b, c;
	union {
		int pad[4];
		struct {
			int status;
			compat_s64 utime;
			compat_s64 stime;
		} _sigchld_x32;
	} _sifields;
};

_Static_assert(_Alignof(struct compat_siginfo_like) == 4, "compat struct align 4");
_Static_assert(__builtin_offsetof(struct compat_siginfo_like, _sifields) == 12,
	       "_sifields offset");
_Static_assert(__builtin_offsetof(struct compat_siginfo_like,
				  _sifields._sigchld_x32.utime) == 16,
	       "utime offset");
_Static_assert(sizeof(((struct compat_siginfo_like *)0)->_sifields._sigchld_x32) ==
	       5 * sizeof(int), "_sigchld_x32 size");

/* Array elements and inline-copied local structs inherit reduced typedef alignment */
static compat_s64 compat_arr[2];
_Static_assert(_Alignof(compat_arr) == 4 && sizeof(compat_arr) == 16,
	       "compat_arr align and size");

struct compat_box {
	char c;
	compat_s64 arr[2];
};
_Static_assert(_Alignof(struct compat_box) == 4 && sizeof(struct compat_box) == 20,
	       "compat_box align and size");

static inline int check_inline_local_struct(void)
{
	struct local_s {
		char c;
		compat_s64 x;
	};
	return sizeof(struct local_s) == 12 && __alignof__(struct local_s) == 4;
}

static void check_param_decay(compat_s64 a[2])
{
	_Static_assert(_Alignof(a) == _Alignof(void *), "decayed array param align");
	(void)a;
}

/* Unpacked struct members and _Alignas must not reduce alignment */
struct unpacked_member_no_reduce {
	char c;
	s64 m_raw __attribute__((aligned(4)));
};
_Static_assert(__builtin_offsetof(struct unpacked_member_no_reduce, m_raw) == 8 &&
	       _Alignof(struct unpacked_member_no_reduce) == 8,
	       "unpacked member keeps base alignment");

struct unpacked_td_member_no_reduce {
	char c;
	compat_s64 m_td __attribute__((aligned(2)));
};
_Static_assert(__builtin_offsetof(struct unpacked_td_member_no_reduce, m_td) == 4 &&
	       _Alignof(struct unpacked_td_member_no_reduce) == 4,
	       "unpacked member keeps typedef alignment");

static _Alignas(4) s64 alignas_var;
_Static_assert(_Alignof(alignas_var) == 8, "_Alignas cannot reduce alignment");

int check_all(void)
{
	return check_inline_local_struct();
}

/*
 * check-name: typedef-aligned-reduce
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$1
 */
