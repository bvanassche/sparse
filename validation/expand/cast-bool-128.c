enum E1 : bool {
	A = (unsigned _BitInt(128))1 << 64,
};

/*
 * check-name: cast-bool-128
 * check-command: sparse -m64 -std=c23 -Wno-decl $file
 *
 * check-error-start
expand/cast-bool-128.c:2:9: error: enumerator value outside the range of underlying type
 * check-error-end
 */
