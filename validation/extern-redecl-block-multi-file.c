/*
 * Block-scope extern declarations in an earlier translation unit must not
 * suppress conflict detection between block-scope extern declarations in
 * this translation unit, nor conflict with file-scope declarations here.
 */
void tu2_first(void)
{
	extern int blk_var;
	extern int file_var;
	extern int tu1_fn_def(void);
	extern long tu1_file_blk_def;
	extern long tu1_file_blk_ext;

	(void)blk_var;
	(void)file_var;
	(void)tu1_fn_def;
	(void)tu1_file_blk_def;
	(void)tu1_file_blk_ext;
}

void tu2_second(void)
{
	extern long blk_var;
	extern long file_var;
	extern long tu1_fn_def(void);

	(void)blk_var;
	(void)file_var;
	(void)tu1_fn_def;
}

long tu1_only_blk;
int tu1_file_blk_def;
extern int tu1_file_blk_ext;

/*
 * check-name: extern-redecl-block-multi-file
 * check-command: sparse -Wno-decl ./extern-redecl-block-multi-file.inc $file
 *
 * check-error-start
extern-redecl-block-multi-file.c:33:5: error: symbol 'tu1_file_blk_def' redeclared with different type (different type sizes):
extern-redecl-block-multi-file.c:33:5:    int [addressable] [toplevel] tu1_file_blk_def
extern-redecl-block-multi-file.c:11:21: note: previously declared as:
extern-redecl-block-multi-file.c:11:21:    long extern tu1_file_blk_def
extern-redecl-block-multi-file.c:23:21: error: symbol 'blk_var' redeclared with different type (different type sizes):
extern-redecl-block-multi-file.c:23:21:    long extern blk_var
extern-redecl-block-multi-file.c:8:20: note: previously declared as:
extern-redecl-block-multi-file.c:8:20:    int extern blk_var
extern-redecl-block-multi-file.c:24:21: error: symbol 'file_var' redeclared with different type (different type sizes):
extern-redecl-block-multi-file.c:24:21:    long extern file_var
extern-redecl-block-multi-file.c:9:20: note: previously declared as:
extern-redecl-block-multi-file.c:9:20:    int extern file_var
extern-redecl-block-multi-file.c:25:21: error: symbol 'tu1_fn_def' redeclared with different type (different type sizes):
extern-redecl-block-multi-file.c:25:21:    long extern [addressable] [signed] tu1_fn_def( ... )
extern-redecl-block-multi-file.c:10:20: note: previously declared as:
extern-redecl-block-multi-file.c:10:20:    int extern [addressable] [signed] tu1_fn_def( ... )
extern-redecl-block-multi-file.c:34:12: error: symbol 'tu1_file_blk_ext' redeclared with different type (different type sizes):
extern-redecl-block-multi-file.c:34:12:    int extern [addressable] [toplevel] tu1_file_blk_ext
extern-redecl-block-multi-file.c:12:21: note: previously declared as:
extern-redecl-block-multi-file.c:12:21:    long extern tu1_file_blk_ext
 * check-error-end
 */
