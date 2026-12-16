/*
 * Re-evaluating a static compound literal after a referenced tag completes
 * must not suppress newly introduced type errors or initializer warnings
 * when the earlier pre-completion evaluation emitted no diagnostics.
 */
enum e_s41 : unsigned char;
struct box_s41 {
	char pad;
	enum e_s41 e;
};

static inline char cl_str(void)
{
	return (static const char[sizeof(struct box_s41) == 2 ? 10 : 2]){"abcdef"}[0];
}

static inline char cl_huge(void)
{
	return (static const char[sizeof(struct box_s41) == 2 ? 2 : (1ULL << 61)]){0}[0];
}

enum {
	P1 = __builtin_constant_p(cl_str()),
	P2 = __builtin_constant_p(cl_huge()),
};

enum e_s41 : unsigned char { E41 = 1 } __attribute__((aligned(16)));

int live_str(void)
{
	return cl_str();
}

int live_huge(void)
{
	return cl_huge();
}

/*
 * check-name: typeof-replay-cl-reeval-new-diag
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
typeof-replay-cl-reeval-new-diag.c:14:74: warning: too long initializer-string for array of char
typeof-replay-cl-reeval-new-diag.c:19:34: error: array is too large
 * check-error-end
 */
