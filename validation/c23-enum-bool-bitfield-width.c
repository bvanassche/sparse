/*
 * A bitfield of type enum : bool must have width at most 1, matching
 * effective_int_width() and GCC/Clang.
 */
enum eb : bool { EB0, EB1 };

struct S_ok {
	enum eb a : 1;
};

struct S_bad {
	enum eb b : 2;
};

int check_sizes(void)
{
	return (int)(sizeof(struct S_ok) + sizeof(struct S_bad));
}

/*
 * check-name: c23-enum-bool-bitfield-width
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
c23-enum-bool-bitfield-width.c:12:19: error: bitfield 'b' is wider (2) than its type (bool enum eb)
 * check-error-end
 */
