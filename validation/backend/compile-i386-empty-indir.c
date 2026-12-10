/*
 * Indirect loads and stores of 0-byte empty structs must not emit 32-bit movl
 * accesses that read or overwrite adjacent memory.
 */
struct E {};

struct WithE {
	struct E e;
	int guard;
};

int test_empty_overwrite(void)
{
	struct WithE w;
	struct E zero = {};

	w.guard = 0x12345678;
	w.e = zero;
	return w.guard;
}

void copy_empty(struct E *dst, struct E *src)
{
	*dst = *src;
}

/*
 * check-name: compile-i386-empty-indir
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^test_empty_overwrite:
 * check-output-contains: ^copy_empty:
 * check-output-pattern(1): movl[[:space:]]*(%eax), %ecx
 * check-output-excludes: movl[[:space:]]*%ecx, (%eax)
 */
