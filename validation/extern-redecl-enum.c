/*
 * Enumeration constants have no linkage (ISO C11 6.2.2p6), so a block-scope
 * extern declaration with the same identifier hides an outer file-scope
 * enumerator instead of conflicting with it. Same-scope redeclarations must
 * still be rejected.
 */
enum { e_int = 1, e_long = 2, e_fn = 3, e_fn2 = 4 };
struct s_wrap { enum { e_struct = 1 } a; };

void f_hide_file_enum(void)
{
	extern int e_int;
	extern long e_long;
	extern void e_fn(void);
	void e_fn2(void);
	extern int e_struct;

	(void)e_int;
	(void)e_long;
	(void)e_fn;
	(void)e_fn2;
	(void)e_struct;
}

enum { e_same_file = 1 };
extern int e_same_file;

void f_same_block_enum(void)
{
	enum { e_same_blk = 1 };
	extern int e_same_blk;

	(void)e_same_blk;
}

/*
 * check-name: extern-redecl-enum
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
extern-redecl-enum.c:26:12: error: symbol 'e_same_file' redeclared with different type (different signedness):
extern-redecl-enum.c:26:12:    int extern [addressable] [toplevel] e_same_file
extern-redecl-enum.c:25:8: note: previously declared as:
extern-redecl-enum.c:25:8:    unsigned int enum <noident> [toplevel] e_same_file
extern-redecl-enum.c:31:20: error: symbol 'e_same_blk' redeclared with different type (different signedness):
extern-redecl-enum.c:31:20:    int extern e_same_blk
extern-redecl-enum.c:30:16: note: previously declared as:
extern-redecl-enum.c:30:16:    unsigned int enum <noident> e_same_blk
 * check-error-end
 */
