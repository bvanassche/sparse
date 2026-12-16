enum eb : _Bool {
	EB0 = 0,
	EB1 = 1,
};

union ueb {
	enum eb b;
	unsigned char c;
};

int read_enum_bool_union(int cond, unsigned char v)
{
	union ueb u;

	if (cond)
		u.c = v;
	else
		u.c = 2;
	return u.b;
}

/*
 * check-name: llvm-ssa-union-enum-bool
 * check-command: sparse-llvm-dis -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: store i8 %.*, ptr @u
 * check-output-contains: store i8 2, ptr @u
 * check-output-contains: load i1, ptr @u
 * check-output-contains: zext i1 %.* to i32
 */
