_Float128 cse_inc_dec(_Float128 x)
{
	x += 1;
	return x + (_Float128)1.0;
}

/*
 * check-name: cse-b128-incdec
 * check-command: test-linearize -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): setfval\\.128
 */
