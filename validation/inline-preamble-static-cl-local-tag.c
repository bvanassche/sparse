struct sf {
	int x;
} __attribute__((address_space(1)));

int tu2_f(void)
{
	return check_pinned_typeof_struct(2) + check_same_tu_compat() +
	       check_same_tu_compat();
}

/*
 * check-name: inline-preamble-static-cl-local-tag
 * check-command: sparse -std=gnu23 -Wno-decl -include ./inline-preamble-static-cl-local-tag.inc ./inline-preamble-static-cl-local-tag-tu1.inc $file
 */
