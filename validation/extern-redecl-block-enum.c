/*
 * File-scope enumerators have no linkage and must neither conflict with
 * block-scope extern declarations nor block cross-block chaining through
 * NS_BLOCK_EXTERN. Parse-time-evaluated attribute expressions must also not
 * prevent cross-block or file-scope conflict checking.
 */
void f1(void)
{
	extern long e_mid_ok;
	(void)e_mid_ok;
}
enum { e_mid_ok = 1 };
void g1(void)
{
	extern long e_mid_ok;
	(void)e_mid_ok;
}

void f2(void)
{
	extern int e_mid_bad;
	(void)e_mid_bad;
}
enum { e_mid_bad = 1 };
void g2(void)
{
	extern unsigned int e_mid_bad;
	(void)e_mid_bad;
}

enum { e_before_two = 1 };
void f3(void)
{
	extern int e_before_two;
	(void)e_before_two;
}
void g3(void)
{
	extern long e_before_two;
	(void)e_before_two;
}

void f_aligned_file(void)
{
	extern int __attribute__((aligned(sizeof(({ 1; }))))) a_file;
	(void)&a_file;
}
long a_file;

void f_aligned_cross1(void)
{
	extern int __attribute__((aligned(sizeof(({ 1; }))))) a_cross;
	(void)&a_cross;
}
void f_aligned_cross2(void)
{
	extern long a_cross;
	(void)&a_cross;
}

/*
 * check-name: extern-redecl-block-enum
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
extern-redecl-block-enum.c:48:6: error: symbol 'a_file' redeclared with different type (different type sizes):
extern-redecl-block-enum.c:48:6:    long [addressable] [toplevel] [aligned] a_file
extern-redecl-block-enum.c:45:63: note: previously declared as:
extern-redecl-block-enum.c:45:63:    int extern [addressable] [aligned] a_file
extern-redecl-block-enum.c:27:29: error: symbol 'e_mid_bad' redeclared with different type (different signedness):
extern-redecl-block-enum.c:27:29:    unsigned int extern e_mid_bad
extern-redecl-block-enum.c:21:20: note: previously declared as:
extern-redecl-block-enum.c:21:20:    int extern e_mid_bad
extern-redecl-block-enum.c:39:21: error: symbol 'e_before_two' redeclared with different type (different type sizes):
extern-redecl-block-enum.c:39:21:    long extern e_before_two
extern-redecl-block-enum.c:34:20: note: previously declared as:
extern-redecl-block-enum.c:34:20:    int extern e_before_two
extern-redecl-block-enum.c:57:21: error: symbol 'a_cross' redeclared with different type (different type sizes):
extern-redecl-block-enum.c:57:21:    long extern [addressable] [aligned] a_cross
extern-redecl-block-enum.c:52:63: note: previously declared as:
extern-redecl-block-enum.c:52:63:    int extern [addressable] [aligned] a_cross
 * check-error-end
 */
