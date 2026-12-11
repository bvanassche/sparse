enum eb : _Bool { F, T };

unsigned _BitInt(5) f_u5(enum eb x)
{
	return (unsigned _BitInt(5))x;
}

signed _BitInt(5) f_s5(enum eb x)
{
	return (signed _BitInt(5))x;
}

/*
 * check-name: llvm-enum-bool-cast
 * check-command: sparse-llvm-dis -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): zext i1 %ARG1\\. to i8
 * check-output-excludes: bitcast i1
 */
