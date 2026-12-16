/*
 * Advancing past the end of a fixed-size array inside a high-index flexible
 * array must exit the fixed-size array before checking INT_MAX bounds for a
 * nonexistent next element.
 */
struct big {
	char c[16];
};

struct elem {
	struct big a[1];
	char b;
};

struct flex {
	struct elem arr[];
};

struct flex f_valid = {
	.arr[126322566].a[0] = { { 1 } },
	2,
};

struct elem_only {
	struct big a[1];
};

struct flex_only {
	struct elem_only arr[];
};

struct flex_only f_excess = {
	.arr[134217726].a = { [0] = { { 1 } }, { { 2 } } },
};

/*
 * check-name: flex-array-positional-intmax
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
flex-array-positional-intmax.c:33:48: warning: excessive elements in array initializer
 * check-error-end
 */
