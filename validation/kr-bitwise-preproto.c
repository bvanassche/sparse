typedef unsigned short __attribute__((bitwise)) be16;

void f_void(void);
void f_void() {}

void f_narrow(int);
void f_narrow(x)
	be16 x;
{
	(void)x;
}

void call_void(void)
{
	f_void(1);
}

void call_narrow(be16 b)
{
	f_narrow(1);
	f_narrow(b);
}

/*
 * check-name: kr-bitwise-preproto
 * check-command: sparse -std=gnu17 -Wbitwise -Wno-decl $file
 *
 * check-error-start
kr-bitwise-preproto.c:4:13: warning: non-ANSI function declaration of function 'f_void'
kr-bitwise-preproto.c:8:9: warning: non-ANSI definition of function 'f_narrow'
kr-bitwise-preproto.c:15:15: error: too many arguments for function f_void
kr-bitwise-preproto.c:21:18: warning: incorrect type in argument 1 (different base types)
kr-bitwise-preproto.c:21:18:    expected int
kr-bitwise-preproto.c:21:18:    got restricted be16 [usertype] b
 * check-error-end
 */
