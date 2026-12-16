typedef _Bool __attribute__((bitwise)) bw_bool;

int kr_bool(b)
	bw_bool b;
{
	return b;
}

/*
 * check-name: compile-i386-bitwise-bool-kr
 * check-command: compile -m32 -Wno-decl -std=gnu17 $file
 *
 * check-output-ignore
 * check-output-contains: testl
 * check-output-contains: setnz
 *
 * check-error-start
backend/compile-i386-bitwise-bool-kr.c:4:9: warning: non-ANSI definition of function 'kr_bool'
backend/compile-i386-bitwise-bool-kr.c:6:16: warning: incorrect type in return expression (different base types)
backend/compile-i386-bitwise-bool-kr.c:6:16:    expected int
backend/compile-i386-bitwise-bool-kr.c:6:16:    got restricted bw_bool [usertype] b
 * check-error-end
 */
