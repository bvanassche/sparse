/*
 * Map _Float128 onto the LLVM fp128 type instead of dying with "invalid
 * bit size" and convert its constants without rounding them to double.
 */
_Float128 q1 = 1.5;
_Float128 q2 = 0x1.23456789abcdef12p+3L;
_Float128 q3 = 0x1.123456789abcdp+1000;
_Float128 q4 = -1.0 / 0.0;
_Float128 qa[2] = { 2, 7 };

_Float128 mul(_Float128 a, double d)
{
	return a * 2.5 + d;
}

double to_double(_Float128 a)
{
	return a;
}

/*
 * check-name: llvm-float128-data
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @q1 = global fp128 \\(1\\.5\\|0xL00000000000000003FFF800000000000\\)
 * check-output-contains: @q2 = global fp128 .*400223456789ABCD
 * check-output-contains: @q2 = global fp128 .*EF12000000000000
 * check-output-contains: @q3 = global fp128 .*43E7123456789ABC
 * check-output-contains: @q3 = global fp128 .*D000000000000000
 * check-output-contains: @q4 = global fp128 \\(-inf\\|0xL0000000000000000FFFF000000000000\\)
 * check-output-contains: @qa = global \\[2 x fp128\\] \\[fp128 \\(2\\.0*e+00\\|0xL00000000000000004000000000000000\\), fp128 \\(7\\.0*e+00\\|0xL00000000000000004001C00000000000\\)\\]
 * check-output-contains: fmul fp128 %ARG1\\., \\(2\\.5\\|0xL00000000000000004000400000000000\\)
 * check-output-contains: fpext double %ARG2\\. to fp128
 * check-output-contains: fptrunc fp128 %ARG1\\. to double
 *
 * check-error-start
backend/llvm-float128-data.c:8:21: warning: division by zero
 * check-error-end
 */
