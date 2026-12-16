/*
 * Dead if-branch detection must fold constant pointer subtractions (such as
 * *((a + 3) - 1), ((&s[1]) - 1)->a, and compound-literal pointer offsets)
 * just like pointer additions, suppressing warnings in dead arms while
 * keeping live arms active.
 */
typedef unsigned int __attribute__((bitwise)) be32;

struct S {
	int a;
	int b;
};

static constexpr int a[4] = { 1, 2, 0, 4 };
static constexpr struct S s[2] = { { 0, 1 }, { 1, 2 } };

int test_dead_ptr_sub(be32 v)
{
	if (*(a + 2))
		(void)(v == 1);
	if (*((a + 3) - 1))
		(void)(v == 1);
	if (((a + 3) - 1)[0])
		(void)(v == 1);
	if (((&s[1]) - 1)->a)
		(void)(v == 1);
	if (*(((constexpr int[]){ 0, 1 } + 1) - 1))
		(void)(v == 1);
	if (*(((static constexpr int[]){ 0, 1 } + 1) - 1))
		(void)(v == 1);
	if (*((a + 3) - 3))
		(void)(v == 1);
	return 0;
}

/*
 * check-name: dead-if-ptr-sub-const
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
dead-if-ptr-sub-const.c:32:24: warning: restricted be32 degrades to integer
 * check-error-end
 */
