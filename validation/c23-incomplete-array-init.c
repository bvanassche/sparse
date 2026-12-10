/*
 * Unsized arrays of incomplete tags with C23 empty or invalid initializers
 * must not be re-examined on every subsequent use (which would emit duplicate
 * errors and suppress warnings in unrelated functions).
 */
struct s;
struct s a[] = {};
struct s b[] = { 0 };

enum e;
enum e c[] = {};

static void f(void)
{
	(void)a;
	(void)b;
	(void)c;
	int *p = 1;
	(void)p;
}

/*
 * check-name: c23-incomplete-array-init
 * check-command: sparse -std=c23 -Wno-decl $file
 *
 * check-error-start
c23-incomplete-array-init.c:7:10: error: empty initializer for incomplete array
c23-incomplete-array-init.c:11:8: error: empty initializer for incomplete array
c23-incomplete-array-init.c:18:18: warning: incorrect type in initializer (different base types)
c23-incomplete-array-init.c:18:18:    expected int *p
c23-incomplete-array-init.c:18:18:    got int
 * check-error-end
 */
