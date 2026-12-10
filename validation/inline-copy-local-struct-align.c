/*
 * Duplicating body-local structs/unions in inline functions must preserve
 * typedef-inherited alignment and packed member/struct alignments.
 */
typedef int aligned16_int __attribute__((aligned(16)));
typedef struct { char c; } aligned16_struct __attribute__((aligned(16)));
typedef char aligned16_arr[4] __attribute__((aligned(16)));
typedef struct __attribute__((aligned(16))) { char c; } struct_aligned16;

static inline int f_td_int(void)
{
	struct s { char tag; aligned16_int x; };
	return (int)(sizeof(struct s) == 32 && __alignof__(struct s) == 16);
}

static inline int f_td_struct(void)
{
	struct s { char tag; aligned16_struct x; };
	return (int)(sizeof(struct s) == 32 && __alignof__(struct s) == 16);
}

static inline int f_td_arr(void)
{
	struct s { char tag; aligned16_arr x; };
	return (int)(sizeof(struct s) == 32 && __alignof__(struct s) == 16);
}

static inline int f_packed_member(void)
{
	struct s { char tag; int x __attribute__((packed)); } v;
	return (int)(sizeof(v) == 1 + sizeof(int) && __alignof__(v.x) == 1);
}

static inline int f_packed_struct_td_align(void)
{
	struct __attribute__((packed)) s { char tag; aligned16_int x; };
	return (int)(sizeof(struct s) == 1 + sizeof(int) && __alignof__(struct s) == 1);
}

static inline int f_packed_struct_attr_align(void)
{
	struct __attribute__((packed)) s { char tag; int x __attribute__((aligned(16))); };
	return (int)(sizeof(struct s) == 32 && __alignof__(struct s) == 16);
}

static inline int f_struct_packed_and_aligned(void)
{
	struct __attribute__((packed, aligned(2))) s { char tag; int x; };
	return (int)(sizeof(struct s) == ((1 + sizeof(int) + 1) & ~(sizeof(int) ? 1UL : 1UL)) &&
		     __alignof__(struct s) == 2);
}

static inline int f_member_packed_and_aligned(void)
{
	struct s { char tag; int x __attribute__((packed, aligned(2))); } v;
	return (int)(sizeof(v) == 2 + sizeof(int) && __alignof__(v.x) == 2);
}

static inline int f_struct_align_attr_on_type(void)
{
	struct s { char tag; struct_aligned16 x; };
	return (int)(sizeof(struct s) == 32 && __alignof__(struct s) == 16);
}

static inline int f_td_align_with_packed_member(void)
{
	struct s { char tag; aligned16_int x __attribute__((packed)); } v;
	return (int)(sizeof(v) == 1 + sizeof(int) && __alignof__(v.x) == 1);
}

static inline int f_nested_anon_packed(void)
{
	struct s {
		char tag;
		struct { int a; } __attribute__((packed)) inner;
	} v;
	return (int)(sizeof(v) == 1 + sizeof(int) && __alignof__(v.inner) == 1);
}

static inline int f_bitfield_td_align(void)
{
	struct s { char tag; aligned16_int b : 3; };
	return (int)(sizeof(struct s) == 16 && __alignof__(struct s) == 16);
}

static inline int f_alignas_member(void)
{
	struct s { char tag; _Alignas(16) int x; };
	return (int)(sizeof(struct s) == 32 && __alignof__(struct s) == 16);
}

static inline int f_c23_attr_member(void)
{
	struct s { char tag; int x [[gnu::aligned(16)]]; };
	return (int)(sizeof(struct s) == 32 && __alignof__(struct s) == 16);
}

static inline int f_c23_attr_ptr(void)
{
	struct s { char tag; int (*p [[gnu::aligned(16)]]); };
	return (int)(sizeof(struct s) == 32 && __alignof__(struct s) == 16);
}

static inline int f_c23_attr_packed_aligned(void)
{
	struct s { char tag; int x [[gnu::packed, gnu::aligned(16)]]; };
	return (int)(sizeof(struct s) == 32 && __alignof__(struct s) == 16);
}

static inline int f_paren_ptr_td_align(void)
{
	struct s { char tag; aligned16_int (*p); };
	return (int)(__alignof__(struct s) == __alignof__(void *) &&
		     __builtin_offsetof(struct s, p) == __alignof__(void *));
}

static inline int f_dparen_ptr_td_align(void)
{
	struct s { char tag; aligned16_int ((*p)); };
	return (int)(__alignof__(struct s) == __alignof__(void *) &&
		     __builtin_offsetof(struct s, p) == __alignof__(void *));
}

static inline int f_fn_ptr_td_align(void)
{
	struct s { char tag; aligned16_int (*fn)(void); };
	return (int)(__alignof__(struct s) == __alignof__(void *) &&
		     __builtin_offsetof(struct s, fn) == __alignof__(void *));
}

typedef struct { char b[16]; } raw16_struct;
typedef raw16_struct __attribute__((aligned(16))) aligned16_struct16;

static inline int f_arr_ptr_td_align(void)
{
	struct s { char tag; aligned16_struct16 (*p)[2]; };
	return (int)(__alignof__(struct s) == __alignof__(void *) &&
		     __builtin_offsetof(struct s, p) == __alignof__(void *));
}

static inline int f_typeof_td_align(void)
{
	struct s { char tag; typeof(aligned16_int) x; };
	return (int)(sizeof(struct s) == 32 && __alignof__(struct s) == 16);
}

static inline int f_typeof_unqual_td_align(void)
{
	struct s { char tag; typeof_unqual(aligned16_int) x; };
	return (int)(sizeof(struct s) == 32 && __alignof__(struct s) == 16);
}

static inline int f_typeof_td_packed_override(void)
{
	struct s { char tag; typeof(aligned16_int) x __attribute__((packed)); } v;
	return (int)(sizeof(v) == 1 + sizeof(int) && __alignof__(v.x) == 1);
}

int check_all(void)
{
	return (f_td_int() << 0) |
	       (f_td_struct() << 1) |
	       (f_td_arr() << 2) |
	       (f_packed_member() << 3) |
	       (f_packed_struct_td_align() << 4) |
	       (f_packed_struct_attr_align() << 5) |
	       (f_struct_packed_and_aligned() << 6) |
	       (f_member_packed_and_aligned() << 7) |
	       (f_struct_align_attr_on_type() << 8) |
	       (f_td_align_with_packed_member() << 9) |
	       (f_nested_anon_packed() << 10) |
	       (f_bitfield_td_align() << 11) |
	       (f_alignas_member() << 12) |
	       (f_c23_attr_member() << 13) |
	       (f_c23_attr_ptr() << 14) |
	       (f_c23_attr_packed_aligned() << 15) |
	       (f_paren_ptr_td_align() << 16) |
	       (f_dparen_ptr_td_align() << 17) |
	       (f_fn_ptr_td_align() << 18) |
	       (f_arr_ptr_td_align() << 19) |
	       (f_typeof_td_align() << 20) |
	       (f_typeof_unqual_td_align() << 21) |
	       (f_typeof_td_packed_override() << 22);
}

/*
 * check-name: inline-copy-local-struct-align
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$0x7fffff$
 */
