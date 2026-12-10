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
 * Conflicts between later block-scope extern declarations must be reported
 * even if the first declaration is unprototyped or context-dependent.
 */
void unproto_1(void);
void unproto_1(void)
{
	extern int (*fp_blk)();
	extern int (*fp_file)();
	extern int (*fp_same)();
	extern int (*fp_same)(int);

	(void)fp_blk;
	(void)fp_file;
	(void)fp_same;
}

void unproto_2(void);
void unproto_2(void)
{
	extern int (*fp_blk)(int);
	extern int (*fp_file)(int);
	extern int (*fp_same)(long);

	(void)fp_blk;
	(void)fp_file;
	(void)fp_same;
}

void unproto_3(void);
void unproto_3(void)
{
	extern int (*fp_blk)(long);

	(void)fp_blk;
}

int (*fp_file)(long);

int ctx_1(int n);
int ctx_1(int n)
{
	extern typeof(({ if (n) return 1; 0; })) ctx_chain;
	extern typeof(({ if (n) return 1; 0; })) ctx_file;

	(void)ctx_chain;
	(void)ctx_file;
	return 0;
}

void ctx_2(void);
void ctx_2(void)
{
	extern int ctx_chain;

	(void)ctx_chain;
}

void ctx_3(void);
void ctx_3(void)
{
	extern long ctx_chain;

	(void)ctx_chain;
}

int ctx_file;

/*
 * Conflicts between block-scope extern declarations must also be reported
 * after a visible file-scope unprototyped declaration and when an outer
 * block redeclares a symbol after an inner block's extern declaration.
 */
extern int (*fp_after_file)();
extern int (*fp_after_file_def)();

void after_file_1(void);
void after_file_1(void)
{
	extern int (*fp_after_file)(int);
	extern int (*fp_after_file_def)(int);

	(void)fp_after_file;
	(void)fp_after_file_def;
}

void after_file_2(void);
void after_file_2(void)
{
	extern int (*fp_after_file)(long);

	(void)fp_after_file;
}

int (*fp_after_file_def)(long);

void nested_1(void);
void nested_1(void)
{
	extern int (*fp_nested)();
	extern int (*fp_nested_same)();
	{
		extern int (*fp_nested)();
		extern int (*fp_nested_same)(int);

		(void)fp_nested;
		(void)fp_nested_same;
	}
	{
		extern int (*fp_nested)(int);
		extern int (*fp_nested_same)(long);

		(void)fp_nested;
		(void)fp_nested_same;
	}
}

void nested_2(void);
void nested_2(void)
{
	extern int (*fp_nested)(long);

	(void)fp_nested;
}

void nested_outer_1(void);
void nested_outer_1(void)
{
	extern int (*fp_outer)();
	{
		extern int (*fp_outer)();

		(void)fp_outer;
	}
	extern int (*fp_outer)(int);

	(void)fp_outer;
}

void nested_outer_2(void);
void nested_outer_2(void)
{
	extern int (*fp_outer)(long);

	(void)fp_outer;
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
extern-redecl-block.c:74:5: error: symbol 'fp_file' redeclared with different type (incompatible argument 1 (different type sizes)):
extern-redecl-block.c:74:5:    int ( *[addressable] [toplevel] fp_file )( ... )
extern-redecl-block.c:58:20: note: previously declared as:
extern-redecl-block.c:58:20:    int ( *extern fp_file )( ... )
extern-redecl-block.c:103:5: warning: symbol 'ctx_file' was not declared. Should it be static?
extern-redecl-block.c:131:5: error: symbol 'fp_after_file_def' redeclared with different type (incompatible argument 1 (different type sizes)):
extern-redecl-block.c:131:5:    int ( *[addressable] [toplevel] fp_after_file_def )( ... )
extern-redecl-block.c:117:20: note: previously declared as:
extern-redecl-block.c:117:20:    int ( *extern fp_after_file_def )( ... )
extern-redecl-block.c:18:21: error: symbol 'obj' redeclared with different type (different type sizes):
extern-redecl-block.c:18:21:    long extern obj
extern-redecl-block.c:8:20: note: previously declared as:
extern-redecl-block.c:8:20:    int extern obj
extern-redecl-block.c:19:21: error: symbol 'fn' redeclared with different type (different type sizes):
extern-redecl-block.c:19:21:    long extern [signed] fn( ... )
extern-redecl-block.c:9:20: note: previously declared as:
extern-redecl-block.c:9:20:    int extern [signed] fn( ... )
extern-redecl-block.c:59:20: error: symbol 'fp_same' redeclared with different type (incompatible argument 1 (different type sizes)):
extern-redecl-block.c:59:20:    int ( *extern fp_same )( ... )
extern-redecl-block.c:47:20: note: previously declared as:
extern-redecl-block.c:47:20:    int ( *extern fp_same )( ... )
extern-redecl-block.c:69:20: error: symbol 'fp_blk' redeclared with different type (incompatible argument 1 (different type sizes)):
extern-redecl-block.c:69:20:    int ( *extern fp_blk )( ... )
extern-redecl-block.c:57:20: note: previously declared as:
extern-redecl-block.c:57:20:    int ( *extern fp_blk )( ... )
extern-redecl-block.c:98:21: error: symbol 'ctx_chain' redeclared with different type (different type sizes):
extern-redecl-block.c:98:21:    long extern ctx_chain
extern-redecl-block.c:90:20: note: previously declared as:
extern-redecl-block.c:90:20:    int extern ctx_chain
extern-redecl-block.c:126:20: error: symbol 'fp_after_file' redeclared with different type (incompatible argument 1 (different type sizes)):
extern-redecl-block.c:126:20:    int ( *extern fp_after_file )( ... )
extern-redecl-block.c:116:20: note: previously declared as:
extern-redecl-block.c:116:20:    int ( *extern fp_after_file )( ... )
extern-redecl-block.c:147:28: error: symbol 'fp_nested_same' redeclared with different type (incompatible argument 1 (different type sizes)):
extern-redecl-block.c:147:28:    int ( *extern fp_nested_same )( ... )
extern-redecl-block.c:140:28: note: previously declared as:
extern-redecl-block.c:140:28:    int ( *extern fp_nested_same )( ... )
extern-redecl-block.c:157:20: error: symbol 'fp_nested' redeclared with different type (incompatible argument 1 (different type sizes)):
extern-redecl-block.c:157:20:    int ( *extern fp_nested )( ... )
extern-redecl-block.c:146:28: note: previously declared as:
extern-redecl-block.c:146:28:    int ( *extern fp_nested )( ... )
extern-redecl-block.c:179:20: error: symbol 'fp_outer' redeclared with different type (incompatible argument 1 (different type sizes)):
extern-redecl-block.c:179:20:    int ( *extern fp_outer )( ... )
extern-redecl-block.c:171:20: note: previously declared as:
extern-redecl-block.c:171:20:    int ( *extern fp_outer )( ... )
 * check-error-end
 */
