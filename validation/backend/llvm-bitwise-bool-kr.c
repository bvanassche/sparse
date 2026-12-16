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

int call_kr(bw_bool b, be16 x)
{
	return kr_bw_bool(b) + kr_be16(x);
}

/*
 * check-name: llvm-bitwise-bool-kr
 * check-command: sparse-llvm-dis -std=gnu17 -Wno-decl -D'__force=__attribute__((force))' $file
 *
 * check-output-ignore
 * check-output-contains: define i32 @kr_bw_bool(i32
 * check-output-contains: define i32 @kr_be16(i32
 * check-output-contains: call i32 @kr_bw_bool(i32
 * check-output-contains: call i32 @kr_be16(i32
 * check-error-start
backend/llvm-bitwise-bool-kr.c:5:9: warning: non-ANSI definition of function 'kr_bw_bool'
backend/llvm-bitwise-bool-kr.c:11:9: warning: non-ANSI definition of function 'kr_be16'
 * check-error-end
 */
