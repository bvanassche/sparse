/*
 * Pointer-to-pointer casts (including implicit conversions to void * and
 * constant conditionals folding to a symbol address) must initialize global
 * pointer objects in sparse-llvm instead of falling back to null.
 */
int x;
int arr[4];
void fn(void);

void *p0 = (void *)&x;
void *p1 = (void *)(1 ? &x : (int *)0);
void *p2 = &x;
struct {
	void *p;
} st1 = { (void *)(1 ? &x : (int *)0) };
void *p3 = (void *)arr;
void *p4 = (void *)fn;
void *p5 = (void *)&arr[0];
const void *p6 = (const void *)(char *)&x;
void *p7 = (void *)&arr[2];

/*
 * check-name: llvm-ptr-cast-const-init
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @p0 = global ptr @x
 * check-output-contains: @p1 = global ptr @x
 * check-output-contains: @p2 = global ptr @x
 * check-output-contains: @st1 = global %struct\.anno \{ ptr @x \}
 * check-output-contains: @p3 = global ptr @arr
 * check-output-contains: @p4 = global ptr @fn
 * check-output-contains: @p5 = global ptr @arr
 * check-output-contains: @p6 = global ptr @x
 * check-output-contains: @p7 = global ptr getelementptr \(i8, ptr @arr, i64 8\)
 */
