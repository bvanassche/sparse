enum E1 : bool {
	A = (unsigned _BitInt(128))1 << 64,
};

/*
 * check-name: cast-bool-128
 * check-command: sparse -m64 -std=c23 -Wno-decl $file
 *
 * check-error-start
expand/cast-bool-128.c:2:38: warning: odd constant _Bool cast (10000000000000000 becomes 1)
 * check-error-end
 */
