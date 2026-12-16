struct undef;
int a[(sizeof(struct undef), (1 << 27) + 1)];
_Static_assert(sizeof(a) == 4, "must not wrap to 4");
_Static_assert(sizeof(int[(sizeof(struct undef), (1 << 27) + 1)]) == 4,
	       "probe must not wrap to 4");

/*
 * check-name: array-size-error-no-wrap
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
array-size-error-no-wrap.c:2:8: error: cannot size expression
array-size-error-no-wrap.c:3:26: error: bad integer constant expression
array-size-error-no-wrap.c:3:26: error: static assertion failed: "must not wrap to 4"
array-size-error-no-wrap.c:4:28: error: cannot size expression
array-size-error-no-wrap.c:4:67: error: bad integer constant expression
array-size-error-no-wrap.c:4:67: error: static assertion failed: "probe must not wrap to 4"
 * check-error-end
 */
