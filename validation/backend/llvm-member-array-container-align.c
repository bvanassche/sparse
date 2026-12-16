/*
 * Member dereference on an under-aligned container pointer must propagate
 * clamped container_align onto nested member arrays so array decay preserves
 * the under-aligned load alignment.
 */
struct S3 {
	long arr[2];
};

typedef struct S3 S3Arr[2] __attribute__((aligned(1)));

long read_member_arr(S3Arr a)
{
	auto p = a;
	auto q = p->arr;

	return *q;
}

/*
 * check-name: llvm-member-array-container-align
 * check-command: sparse-llvm-dis -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: load i64, ptr %.*, align 1
 * check-output-excludes: load i64, ptr %.*, align 8
 */
