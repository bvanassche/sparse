typedef _Bool __attribute__((bitwise)) bw_bool;
typedef unsigned short __attribute__((bitwise)) be16;

int kr_bw_bool(b)
	bw_bool b;
{
	return (__force int)b;
}

int kr_be16(x)
	be16 x;
{
	return (__force int)x;
}

/*
 * check-name: linear-bitwise-bool-kr
 * check-command: test-linearize -std=gnu17 -Wno-decl -D'__force=__attribute__((force))' $file
 *
 * check-output-ignore
 * check-output-contains: setne\\.32
 * check-output-excludes: zext\\.32.*(1)
 * check-error-start
linear/bitwise-bool-kr.c:5:9: warning: non-ANSI definition of function 'kr_bw_bool'
linear/bitwise-bool-kr.c:11:9: warning: non-ANSI definition of function 'kr_be16'
 * check-error-end
 */
