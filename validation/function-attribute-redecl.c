/*
 * Function attributes like pure, const and noreturn may be specified on a
 * later declaration or on the definition of a function only. This is e.g.
 * what lib/clz_ctz.c in the Linux kernel does.
 */
int __attribute__((weak)) ctz(int val);
int __attribute__((weak)) __attribute__((const)) ctz(int val)
{
	return val;
}

int pure_fn(int val);
int __attribute__((pure)) pure_fn(int val);
int pure_fn(int val)
{
	return val;
}

void noreturn_fn(void);
void __attribute__((noreturn)) noreturn_fn(void);
void noreturn_fn(void)
{
	for (;;)
		;
}

void noreturn_kw_fn(void);
_Noreturn void noreturn_kw_fn(void)
{
	for (;;)
		;
}

/* Real type differences must still be reported. */
int fn_type(int val);
long __attribute__((pure)) fn_type(int val)
{
	return val;
}

/*
 * A function attribute applies to the declared function and not to the
 * pointer to function that is returned by that function.
 */
void (*ret_fnptr_def(void))(void);
__attribute__((pure)) void (*ret_fnptr_def(void))(void)
{
	return (void *)0;
}

void (*ret_fnptr_later(void))(void);
__attribute__((const)) void (*ret_fnptr_later(void))(void);

void (* __attribute__((noreturn)) ret_fnptr_earlier(void))(void);
void (*ret_fnptr_earlier(void))(void);

/* Function attributes on a function declared via a typedef are allowed. */
typedef int fn_t(int);
fn_t td_fn;
__attribute__((const)) fn_t td_fn;
int td_fn(int val)
{
	return val;
}

/* Function attributes added on a typedef redeclaration must still be reported. */
typedef void fn_td(void);
typedef __attribute__((noreturn)) void fn_td(void);

typedef int pure_td(int);
typedef __attribute__((pure)) int pure_td(int);

/*
 * check-name: function-attribute-redecl
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
function-attribute-redecl.c:68:40: error: symbol 'fn_td' redeclared with different type (different modifiers):
function-attribute-redecl.c:68:40:    void [noreturn] [usertype] fn_td( ... )
function-attribute-redecl.c:67:14: note: previously declared as:
function-attribute-redecl.c:67:14:    void [usertype] fn_td( ... )
function-attribute-redecl.c:71:35: error: symbol 'pure_td' redeclared with different type (different modifiers):
function-attribute-redecl.c:71:35:    int [pure] [usertype] pure_td( ... )
function-attribute-redecl.c:70:13: note: previously declared as:
function-attribute-redecl.c:70:13:    int [signed] [usertype] pure_td( ... )
function-attribute-redecl.c:36:28: error: symbol 'fn_type' redeclared with different type (different type sizes):
function-attribute-redecl.c:36:28:    long extern [addressable] [pure] [signed] [toplevel] fn_type( ... )
function-attribute-redecl.c:35:5: note: previously declared as:
function-attribute-redecl.c:35:5:    int extern [addressable] [signed] [toplevel] fn_type( ... )
 * check-error-end
 */
