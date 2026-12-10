/*
 * A function type declared with an empty parameter list before C23 is
 * compatible with a prototyped function type if the latter has no ellipsis
 * and if the default argument promotions do not change any of its
 * parameter types. See also C11 6.7.6.3p15.
 */
int p_int(int x);
int p_char(char x);
int p_float(float x);
int p_var(int x, ...);

int (*fp_int)() = p_int;
int (*fp_char)() = p_char;
int (*fp_float)() = p_float;
int (*fp_var)() = p_var;
int (*fp_proto)(int) = (int (*)())0;
int (**fpp)(int);
int (**fpp_np)();

void assign(void);
void assign(void)
{
	fpp_np = fpp;
}

int def_compat();
int def_compat(int x)
{
	return x;
}

int def_promoted();
int def_promoted(short x)
{
	return x;
}

int kr_def();
int kr_def(x)
	int x;
{
	return x;
}

/*
 * A K&R-style function definition and a prototype must agree in the number
 * of parameters, also if the identifier list is empty.
 */
int kr_def_proto(int, int);
int kr_def_proto(x)
	int x;
{
	return x;
}

int empty_def_proto(int);
int empty_def_proto()
{
	return 0;
}

int empty_def();
int empty_def()
{
	return 0;
}

/*
 * check-name: unprototyped-fn-compat
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
unprototyped-fn-compat.c:57:21: warning: non-ANSI function declaration of function 'empty_def_proto'
unprototyped-fn-compat.c:63:15: warning: non-ANSI function declaration of function 'empty_def'
unprototyped-fn-compat.c:13:20: warning: incorrect type in initializer (incompatible argument 1 (default argument promotion))
unprototyped-fn-compat.c:13:20:    expected int ( *[addressable] [toplevel] fp_char )( ... )
unprototyped-fn-compat.c:13:20:    got int ( * )( ... )
unprototyped-fn-compat.c:14:21: warning: incorrect type in initializer (incompatible argument 1 (default argument promotion))
unprototyped-fn-compat.c:14:21:    expected int ( *[addressable] [toplevel] fp_float )( ... )
unprototyped-fn-compat.c:14:21:    got int ( * )( ... )
unprototyped-fn-compat.c:15:19: warning: incorrect type in initializer (incompatible variadic arguments)
unprototyped-fn-compat.c:15:19:    expected int ( *[addressable] [toplevel] fp_var )( ... )
unprototyped-fn-compat.c:15:19:    got int ( * )( ... )
unprototyped-fn-compat.c:33:5: error: symbol 'def_promoted' redeclared with different type (incompatible argument 1 (default argument promotion)):
unprototyped-fn-compat.c:33:5:    int extern [addressable] [signed] [toplevel] def_promoted( ... )
unprototyped-fn-compat.c:32:5: note: previously declared as:
unprototyped-fn-compat.c:32:5:    int extern [addressable] [signed] [toplevel] def_promoted( ... )
unprototyped-fn-compat.c:50:5: error: symbol 'kr_def_proto' redeclared with different type (different argument counts):
unprototyped-fn-compat.c:50:5:    int extern [addressable] [signed] [toplevel] kr_def_proto( ... )
unprototyped-fn-compat.c:49:5: note: previously declared as:
unprototyped-fn-compat.c:49:5:    int extern [addressable] [signed] [toplevel] kr_def_proto( ... )
unprototyped-fn-compat.c:57:5: error: symbol 'empty_def_proto' redeclared with different type (different argument counts):
unprototyped-fn-compat.c:57:5:    int extern [addressable] [signed] [toplevel] empty_def_proto( ... )
unprototyped-fn-compat.c:56:5: note: previously declared as:
unprototyped-fn-compat.c:56:5:    int extern [addressable] [signed] [toplevel] empty_def_proto( ... )
 * check-error-end
 */
