int a[4] [[]] __attribute__((aligned(16)));
_Static_assert(_Alignof(a) == 16, "array aligned after C23 attr");

/*
 * check-name: c23-attr-array-gnu
 * check-command: sparse -std=c23 -Wno-decl $file
 */
