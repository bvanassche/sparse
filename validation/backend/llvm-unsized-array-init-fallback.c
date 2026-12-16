/*
 * An extern incomplete array followed by an unsized definition whose
 * initializer falls back to zeroinitialization must replace the earlier
 * [0 x T] global with the sized array global rather than leaving uses stale
 * or emitting a duplicate global.
 */
struct uf {
	int a;
	int b[];
};

extern struct uf a[];
struct uf a[] = { { 1, { 2 } } };

struct uf *get_a(void)
{
	return a;
}

/*
 * check-name: llvm-unsized-array-init-fallback
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @a = global \\[1 x %struct\\.uf\\] zeroinitializer
 * check-error-ignore
 */
