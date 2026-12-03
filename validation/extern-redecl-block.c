/*
 * Declarations with 'extern' in different blocks and later declarations at
 * file scope refer to the same object or function.
 */
void first(void);
void first(void)
{
	extern int obj;
	extern int fn(void);
	extern int same;
	extern int defined_later;
	extern int ok_defined_later;
}

void second(void);
void second(void)
{
	extern long obj;
	extern long fn(void);
	extern int same;
}

long defined_later;
int ok_defined_later;

/* An object with internal linkage is not affected. */
static int internal;

void third(void);
void third(void)
{
	extern int internal;

	internal = 0;
}

/*
 * check-name: extern-redecl-block
 *
 * check-error-start
extern-redecl-block.c:23:6: error: symbol 'defined_later' redeclared with different type (different type sizes):
extern-redecl-block.c:23:6:    long [addressable] [toplevel] defined_later
extern-redecl-block.c:11:20: note: previously declared as:
extern-redecl-block.c:11:20:    int extern defined_later
extern-redecl-block.c:24:5: warning: symbol 'ok_defined_later' was not declared. Should it be static?
extern-redecl-block.c:18:21: error: symbol 'obj' redeclared with different type (different type sizes):
extern-redecl-block.c:18:21:    long extern obj
extern-redecl-block.c:8:20: note: previously declared as:
extern-redecl-block.c:8:20:    int extern obj
extern-redecl-block.c:19:21: error: symbol 'fn' redeclared with different type (different type sizes):
extern-redecl-block.c:19:21:    long extern [signed] fn( ... )
extern-redecl-block.c:9:20: note: previously declared as:
extern-redecl-block.c:9:20:    int extern [signed] fn( ... )
 * check-error-end
 */
