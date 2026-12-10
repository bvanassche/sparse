typedef __int128 a32_t __attribute__((aligned(32)));

struct __attribute__((packed)) S {
	char c;
	__int128 x;
};

struct S2 {
	char c;
	__int128 x __attribute__((aligned(1), packed));
};

struct HasA32 {
	a32_t x;
};

__int128 f_s(struct S *p)
{
	return p->x;
}

__int128 f_s2(struct S2 *p)
{
	return p->x;
}

__int128 f_has_a32(struct HasA32 *p)
{
	return p->x;
}

/*
 * check-name: llvm-packed-int128-align
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): load i128, ptr %0, align 1$
 * check-output-pattern(1): load i128, ptr %0, align 32$
 */
