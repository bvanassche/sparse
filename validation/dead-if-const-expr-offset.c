typedef unsigned int __attribute__((bitwise)) be32;

static constexpr int arr[2] = { 0, 1 };
constexpr int cidx = 0;

void f(be32 b)
{
	int r = 0;

	if (arr[0])
		r += (int)b;
	if (arr[cidx])
		r += (int)b;
	if (arr[0 + 0])
		r += (int)b;
	if (arr[1 - 1])
		r += (int)b;
	if (arr[(int)0])
		r += (int)b;
	(void)r;
}

/*
 * check-name: dead-if-const-expr-offset
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
