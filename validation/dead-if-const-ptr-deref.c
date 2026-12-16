#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct pair {
	int a;
	int b;
};

constexpr int arr_a[2] = { 0, 1 };
constexpr int arr_b[2] = { 1, 0 };
constexpr struct pair cs = { 0, 1 };

void dead_branches(be32 v)
{
	if (*(1 ? arr_a : arr_b))
		(void)(v == 1);
	if (*((void)0, arr_a))
		(void)(v == 1);
	if ((1 ? &cs : &cs)->a)
		(void)(v == 1);
}

void live_branch(be32 v)
{
	if ((1 ? &cs : &cs)->b)
		(void)(v == 1);
}

/*
 * check-name: dead-if-const-ptr-deref
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
dead-if-const-ptr-deref.c:26:24: warning: restricted be32 degrades to integer
 * check-error-end
 */
