struct uf {
	int a;
	union {
		int x;
		long y;
	} u;
};

extern struct uf a[];

struct uf *get_a(void)
{
	return a;
}

struct uf a[] = { { 1, { .x = 2 } } };

/*
 * check-name: llvm-unsized-array-init-ref-fallback
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @a = global \\[1 x %struct\\.uf\\] zeroinitializer
 * check-error-ignore
 */
