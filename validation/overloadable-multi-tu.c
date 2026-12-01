#include "overloadable-multi-tu.h"

static void test_ov_multi_tu(struct ov_mt_foo *p, enum ov_mt_enum e, ov_mt_bw b)
{
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_mt_null((void *)0)), int), "null");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_mt_null(p)), int), "foo");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_mt_null(1)), double), "int");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_mt_unm(p)), int), "unm foo");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_mt_unm(e)), double), "unm enum");
	_Static_assert(__builtin_types_compatible_p(__typeof__(ov_mt_unm(b)), float), "unm bw");
}

/*
 * check-name: overloadable-multi-tu
 * check-command: sparse -Wno-decl $file $file
 */
