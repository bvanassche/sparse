/*
 * Post-'}' attributes must see the struct/union being defined as incomplete
 * for __builtin_offsetof() and member dereferences rather than folding member
 * offsets to 0 before layout has run.
 */
#define offsetof(t, m) __builtin_offsetof(t, m)

struct inner {
	int a;
	int b;
};

struct s_post {
	char a;
	long long b;
} __attribute__((aligned(offsetof(struct s_post, b) == 0 ? 16 : 8)));

struct s_nested {
	char pad;
	struct inner sub;
} __attribute__((aligned(offsetof(struct s_nested, sub.b) == 8 ? 16 : 8)));

struct s_arr {
	char pad;
	int arr[4];
} __attribute__((aligned(offsetof(struct s_arr, arr[1]) == 4 ? 16 : 8)));

struct s_old {
	char a;
	long long b;
} __attribute__((aligned((unsigned long)&((struct s_old *)0)->b == 0 ? 16 : 8)));

/*
 * check-name: reexam-post-attr-offsetof
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
reexam-post-attr-offsetof.c:16:26: error: offsetof of incomplete type 'struct s_post'
reexam-post-attr-offsetof.c:16:58: error: bad constant expression type
reexam-post-attr-offsetof.c:21:26: error: offsetof of incomplete type 'struct s_nested'
reexam-post-attr-offsetof.c:21:64: error: bad constant expression type
reexam-post-attr-offsetof.c:26:26: error: offsetof of incomplete type 'struct s_arr'
reexam-post-attr-offsetof.c:26:62: error: bad constant expression type
reexam-post-attr-offsetof.c:31:61: error: using member 'b' in incomplete struct s_old
reexam-post-attr-offsetof.c:31:27: error: cast from unknown type
reexam-post-attr-offsetof.c:31:70: error: bad constant expression type
 * check-error-end
 */
