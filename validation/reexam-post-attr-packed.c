/*
 * Post-'}' attributes on struct/union/enum definitions must see the tag as
 * still incomplete (matching GCC and Clang) and apply packed/aligned/mode
 * attributes before marking the tag defined and bumping tag_def_gen.
 */
#define offsetof(type, member) __builtin_offsetof(type, member)

struct s_gen {
	char a;
	long long b;
} __attribute__((aligned(_Generic((struct s_gen *)0, struct s_gen *: 1)), packed));
_Static_assert(offsetof(struct s_gen, b) == 1, "s_gen off");
_Static_assert(sizeof(struct s_gen) == 1 + sizeof(long long), "s_gen sz");
_Static_assert(_Alignof(struct s_gen) == 1, "s_gen al");

struct s_gen2 {
	char a;
	long long b;
} __attribute__((packed, aligned(_Generic((struct s_gen2 *)0, struct s_gen2 *: 2))));
_Static_assert(offsetof(struct s_gen2, b) == 1, "s_gen2 off");
_Static_assert(sizeof(struct s_gen2) == ((1 + sizeof(long long) + 1) & ~1UL), "s_gen2 sz");
_Static_assert(_Alignof(struct s_gen2) == 2, "s_gen2 al");

struct s_typeof {
	char a;
	long long b;
} __attribute__((aligned(sizeof(typeof(struct s_typeof) *) ? 1 : 1), packed));
_Static_assert(offsetof(struct s_typeof, b) == 1, "s_typeof off");
_Static_assert(sizeof(struct s_typeof) == 1 + sizeof(long long), "s_typeof sz");
_Static_assert(_Alignof(struct s_typeof) == 1, "s_typeof al");

struct s_btcp {
	char a;
	long long b;
} __attribute__((aligned(__builtin_types_compatible_p(struct s_btcp, struct s_btcp) ? 1 : 1), packed));
_Static_assert(offsetof(struct s_btcp, b) == 1, "s_btcp off");
_Static_assert(sizeof(struct s_btcp) == 1 + sizeof(long long), "s_btcp sz");
_Static_assert(_Alignof(struct s_btcp) == 1, "s_btcp al");

enum e_gen { EA = 1 } __attribute__((aligned(_Generic((enum e_gen *)0, enum e_gen *: 1)), packed));
enum e_gen e_gen_arr[2];
_Static_assert(sizeof(enum e_gen) == 1, "e_gen sz");
_Static_assert(_Alignof(enum e_gen) == 1, "e_gen al");

enum e_gen_rev { EB = 1 } __attribute__((packed, aligned(_Generic((enum e_gen_rev *)0, enum e_gen_rev *: 1))));
enum e_gen_rev e_gen_rev_arr[2];
_Static_assert(sizeof(enum e_gen_rev) == 1, "e_gen_rev sz");
_Static_assert(_Alignof(enum e_gen_rev) == 1, "e_gen_rev al");

enum e_pos { EP = 1 } __attribute__((mode(QI)));
enum e_neg { EN = -1 } __attribute__((mode(QI)));
_Static_assert(sizeof(enum e_pos) == 1, "e_pos sz");
_Static_assert(sizeof(enum e_neg) == 1, "e_neg sz");
_Static_assert((enum e_pos)-1 > 0, "e_pos unsigned");
_Static_assert((enum e_neg)-1 < 0, "e_neg signed");

enum late_e : unsigned char;
struct box {
	enum late_e x;
};
enum late_e : unsigned char {
	LATE_A = 1,
} __attribute__((aligned(sizeof(struct box) * 16)));
_Static_assert(_Alignof(enum late_e) == 16, "late_e al");
_Static_assert(_Alignof(struct box) == 16, "box al");
_Static_assert(sizeof(struct box) == 16, "box sz");

struct bad_s {
	int a[];
	int x;
} __attribute__((aligned(_Generic((struct bad_s *)0, struct bad_s *: 4))));

union bad_u {
	int a[];
} __attribute__((aligned(_Generic((union bad_u *)0, union bad_u *: 4))));

int use_bad(void)
{
	return (int)(sizeof(struct bad_s) + sizeof(union bad_u));
}

/*
 * check-name: reexam-post-attr-packed
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
reexam-post-attr-packed.c:40:6: warning: Clang and GCC treat 'packed' and 'aligned' attributes on enum types differently
reexam-post-attr-packed.c:45:6: warning: Clang and GCC treat 'packed' and 'aligned' attributes on enum types differently
reexam-post-attr-packed.c:69:13: error: flexible array member 'a' is not last
reexam-post-attr-packed.c:74:13: error: flexible array member 'a' in a union
 * check-error-end
 */
