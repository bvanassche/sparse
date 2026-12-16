extern int __attribute__((weak)) weak_arr[2];
extern int __attribute__((aligned(16))) al_arr[2];
extern int plain_arr[2];

_Static_assert(__builtin_has_attribute(weak_arr, weak), "arr weak");
_Static_assert(!__builtin_has_attribute(*weak_arr, weak), "deref arr not weak");
_Static_assert(__builtin_has_attribute(*(&weak_arr), weak), "deref addr arr weak");
_Static_assert(__builtin_has_attribute(al_arr, aligned), "arr aligned");
_Static_assert(!__builtin_has_attribute(*al_arr, aligned), "deref arr not aligned");
_Static_assert(__builtin_has_attribute(*(&al_arr), aligned), "deref addr arr aligned");
_Static_assert(!__builtin_has_attribute(*plain_arr, weak), "deref plain not weak");

/*
 * check-name: builtin-has-attribute-array-deref
 * check-command: sparse -Wno-decl $file
 */
