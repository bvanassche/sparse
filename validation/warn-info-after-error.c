/*
 * A warning suppressed by has_error in one function must not permanently
 * silence info() continuation lines for warnings in subsequent functions.
 */
static void f1(int *p, int __attribute__((noderef)) *q)
{
	(void)(p == q);
	int *x = q;
	(void)x;
}

static void f2(int __attribute__((noderef)) *q)
{
	int *y = q;
	(void)y;
}

/*
 * check-name: warn-info-after-error
 *
 * check-error-start
warn-info-after-error.c:7:18: error: incompatible types in comparison expression (different modifiers):
warn-info-after-error.c:7:18:    int *
warn-info-after-error.c:7:18:    int [noderef] *
warn-info-after-error.c:14:18: warning: incorrect type in initializer (different modifiers)
warn-info-after-error.c:14:18:    expected int *y
warn-info-after-error.c:14:18:    got int [noderef] *q
 * check-error-end
 */
