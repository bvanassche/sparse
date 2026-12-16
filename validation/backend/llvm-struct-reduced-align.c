typedef __int128 __attribute__((aligned(4))) i128_a4;
struct S128_a4 {
	i128_a4 x;
};

struct S128_plain {
	_BitInt(128) x;
};

struct Normal128 {
	__int128 x;
};

typedef struct Normal128 __attribute__((aligned(4))) S_a4_alias;

void copy_a4(struct S128_a4 *d, struct S128_a4 *s)
{
	*d = *s;
}

void copy_bi128(struct S128_plain *d, struct S128_plain *s)
{
	*d = *s;
}

void copy_norm128(struct Normal128 *d, struct Normal128 *s)
{
	*d = *s;
}

void copy_alias(S_a4_alias *d, S_a4_alias *s)
{
	*d = *s;
}

/*
 * check-name: llvm-struct-reduced-align
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: %struct\\.S128_a4 = type { \\[16 x i8\\] }
 * check-output-contains: %struct\\.S128_plain = type { \\[16 x i8\\] }
 * check-output-contains: %struct\\.Normal128 = type { i128 }
 * check-output-contains: load %struct\\.S128_a4, ptr %.*, align 1$
 * check-output-contains: load %struct\\.S128_plain, ptr %.*, align 1$
 * check-output-contains: load %struct\\.Normal128, ptr %.*, align 16$
 * check-output-contains: load %struct\\.Normal128, ptr %.*, align 4$
 */
