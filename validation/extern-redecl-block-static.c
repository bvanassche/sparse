/*
 * Internal-linkage block-scope externs (matching a visible file-scope static)
 * must stay isolated in NS_BLOCK_EXTERN from external-linkage block-scope
 * externs (where the file-scope static is shadowed by a local declaration),
 * while shadowed external-linkage block-scope externs still detect conflicts
 * with each other across blocks.
 */
static int s_ok;
static int s_bad;
static int s_conflict;

void test_isolated(void)
{
	{
		extern int s_ok;
		extern int s_ok;
		extern int s_ok;
		static int *p = &s_ok;
		(void)p;
		(void)s_ok;
	}
	{
		int s_ok = 0;
		(void)s_ok;
		{
			extern double s_ok;
			(void)s_ok;
		}
	}
}

void test_shadowed_conflict(void)
{
	{
		extern int s_bad;
		(void)s_bad;
	}
	{
		int s_bad = 0;
		(void)s_bad;
		{
			extern int s_bad;
			(void)s_bad;
		}
	}
	{
		int s_bad = 0;
		(void)s_bad;
		{
			extern double s_bad;
			(void)s_bad;
		}
	}
}

void test_internal_conflict(void)
{
	{
		extern int s_conflict;
		(void)s_conflict;
	}
	{
		extern double s_conflict;
		(void)s_conflict;
	}
}

/*
 * check-name: extern-redecl-block-static
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
extern-redecl-block-static.c:50:39: error: symbol 's_bad' redeclared with different type (different base types):
extern-redecl-block-static.c:50:39:    double extern s_bad
extern-redecl-block-static.c:42:36: note: previously declared as:
extern-redecl-block-static.c:42:36:    int extern s_bad
extern-redecl-block-static.c:63:31: error: symbol 's_conflict' redeclared with different type (different base types):
extern-redecl-block-static.c:63:31:    double extern static s_conflict
extern-redecl-block-static.c:59:28: note: previously declared as:
extern-redecl-block-static.c:59:28:    int extern static s_conflict
 * check-error-end
 */
