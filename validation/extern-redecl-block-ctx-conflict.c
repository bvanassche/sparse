/* 1. Non-extern context-dependent deferred typeof before extern ctx-dep */
static void foo1(int n)
{
	typeof((int (*)(char (*)[n]))0) f1(void);
	(void)f1;
}

static void bar1(int n)
{
	extern typeof(long (*)(char (*)[n])) f1(void);
	(void)f1;
}

/* 2. Non-extern non-ctx-dep deferred typeof in regular fn before extern ctx-dep */
static void foo2(void)
{
	typeof(int (void)) f2;
	(void)f2;
}

static void bar2(int n)
{
	extern typeof(double (*)(char (*)[n])) f2(void);
	(void)f2;
}

/* 3. Same-function two blocks */
static void two_blocks(int n)
{
	{
		typeof((int (*)(char (*)[n]))0) f3(void);
		(void)f3;
	}
	{
		extern typeof(long (*)(char (*)[n])) f3(void);
		(void)f3;
	}
}

/* 4. Regular fn before static inline caller */
static void foo4(void)
{
	typeof(int (void)) f4;
	(void)f4;
}

static inline void bar4(int n)
{
	extern typeof((long (*)(char (*)[n]))0) f4(void);
	(void)f4;
}

void caller4(int n)
{
	bar4(n);
}

/* 5. Compatible control pair (no diagnostics) */
static void ok1(int n)
{
	typeof((int (*)(char (*)[n]))0) f_ok(void);
	(void)f_ok;
}

static void ok2(int n)
{
	extern typeof((int (*)(char (*)[n]))0) f_ok(void);
	(void)f_ok;
}

/*
 * check-name: extern-redecl-block-ctx-conflict
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla $file
 *
 * check-error-start
extern-redecl-block-ctx-conflict.c:10:46: error: symbol 'f1' redeclared with different type (different type sizes):
extern-redecl-block-ctx-conflict.c:10:46:    long ( *extern [addressable] f1( ... ) )( ... )
extern-redecl-block-ctx-conflict.c:4:41: note: previously declared as:
extern-redecl-block-ctx-conflict.c:4:41:    int ( *extern [addressable] f1( ... ) )( ... )
extern-redecl-block-ctx-conflict.c:23:48: error: symbol 'f2' redeclared with different type (different base types):
extern-redecl-block-ctx-conflict.c:23:48:    double ( *extern [addressable] f2( ... ) )( ... )
extern-redecl-block-ctx-conflict.c:17:28: note: previously declared as:
extern-redecl-block-ctx-conflict.c:17:28:    int extern [addressable] [signed] f2( ... )
extern-redecl-block-ctx-conflict.c:35:54: error: symbol 'f3' redeclared with different type (different type sizes):
extern-redecl-block-ctx-conflict.c:35:54:    long ( *extern [addressable] f3( ... ) )( ... )
extern-redecl-block-ctx-conflict.c:31:49: note: previously declared as:
extern-redecl-block-ctx-conflict.c:31:49:    int ( *extern [addressable] f3( ... ) )( ... )
extern-redecl-block-ctx-conflict.c:49:49: error: symbol 'f4' redeclared with different type (different base types):
extern-redecl-block-ctx-conflict.c:49:49:    long ( *extern f4( ... ) )( ... )
extern-redecl-block-ctx-conflict.c:43:28: note: previously declared as:
extern-redecl-block-ctx-conflict.c:43:28:    int extern [addressable] [signed] f4( ... )
 * check-error-end
 */
