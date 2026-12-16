struct S {
	int (*arr)[1.5];
};

struct S dummy;

int f(struct S *s, int n)
{
	n += (int)__builtin_object_size(
		s + _Generic(1, int: sizeof(*s->arr), default: 0), 0);
	return n + (int)sizeof(*s->arr);
}

/*
 * check-name: probe-ptr-array-unexamined
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
probe-ptr-array-unexamined.c:2:20: error: size of array has non-integer type
 * check-error-end
 */
