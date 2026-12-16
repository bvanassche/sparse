enum eb : _Bool {
	EB0 = 0,
	EB1 = 1,
};

union ueb {
	enum eb b;
	unsigned char c;
};

static int phi_enum_bool_union(int cond, unsigned char v)
{
	union ueb u;

	if (cond)
		u.c = v;
	else
		u.c = 2;
	return u.b;
}

/*
 * check-name: bool-enum-union
 * check-command: test-linearize -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: store\\.8 *%arg2 -> 0\\[u\\]
 * check-output-contains: store\\.8 *\\$2 -> 0\\[u\\]
 * check-output-contains: load\\.8 *%r.* <- 0\\[u\\]
 */
