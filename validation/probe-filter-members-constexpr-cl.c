/*
 * Readonly probes must disable filter_members for anonymous constexpr compound
 * literals and unreferenced constexpr local declarations so shared unexamined
 * pointee records are not examined in place under error suppression.
 */
struct Bad1 {
	int b : 65;
};

struct Bad2 {
	int b : 65;
};

struct S1 {
	struct Bad1 *p;
	int a;
};

struct S2 {
	struct Bad2 *p;
	int a;
};

int f_cl(int x)
{
	char buf[8];

	(void)__builtin_object_size(
		(((constexpr struct S1){}.a) && x) ? buf : buf + 1, 0);
	return sizeof(struct Bad1);
}

int f_decl(void)
{
	char buf[8];

	(void)__builtin_object_size(
		_Generic(({ constexpr struct S2 s = {}; 1; }),
			 int: buf, default: buf + 1), 0);
	return sizeof(struct Bad2);
}

/*
 * check-name: probe-filter-members-constexpr-cl
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
probe-filter-members-constexpr-cl.c:7:15: error: bitfield 'b' is wider (65) than its type (int)
probe-filter-members-constexpr-cl.c:11:15: error: bitfield 'b' is wider (65) than its type (int)
 * check-error-end
 */
