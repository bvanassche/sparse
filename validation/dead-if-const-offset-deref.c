typedef unsigned int __attribute__((bitwise)) u32;

struct S {
	int a;
	int b;
};

static const struct S cs = { 0, 0 };

static void f(u32 v)
{
	constexpr int a[2] = { 0, 0 };
	constexpr struct S s = { 0, 0 };

	if (cs.a)
		(void)(v == 1);
	if (cs.b)
		(void)(v == 1);
	if ((int){ 0 })
		(void)(v == 1);
	if (((const struct S){ 0, 0 }).b)
		(void)(v == 1);
	if (a[1])
		(void)(v == 1);
	if (s.b)
		(void)(v == 1);
}

/*
 * check-name: dead-if-const-offset-deref
 * check-command: sparse -std=gnu23 -Wbitwise $file
 */
