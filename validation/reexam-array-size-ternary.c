struct S;
char a[0 ? 1 : sizeof(struct S)];
struct S {
	int x[4];
};
_Static_assert(sizeof(a) == 16, "reexam ternary array size");

/*
 * check-name: reexam-array-size-ternary
 * check-command: sparse -Wno-decl $file
 */
