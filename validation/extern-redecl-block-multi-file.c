/*
 * Block-scope extern declarations in an earlier translation unit must not
 * suppress conflict detection between block-scope extern declarations in
 * this translation unit, nor conflict with file-scope declarations here.
 */
void tu2_first(void)
{
	extern int blk_var;
	extern int file_var;

	(void)blk_var;
	(void)file_var;
}

void tu2_second(void)
{
	extern long blk_var;
	extern long file_var;

	(void)blk_var;
	(void)file_var;
}

long tu1_only_blk;

/*
 * check-name: extern-redecl-block-multi-file
 * check-command: sparse -Wno-decl ./extern-redecl-block-multi-file.inc $file
 *
 * check-error-start
extern-redecl-block-multi-file.c:17:21: error: symbol 'blk_var' redeclared with different type (different type sizes):
extern-redecl-block-multi-file.c:17:21:    long extern blk_var
extern-redecl-block-multi-file.c:8:20: note: previously declared as:
extern-redecl-block-multi-file.c:8:20:    int extern blk_var
extern-redecl-block-multi-file.c:18:21: error: symbol 'file_var' redeclared with different type (different type sizes):
extern-redecl-block-multi-file.c:18:21:    long extern file_var
extern-redecl-block-multi-file.c:9:20: note: previously declared as:
extern-redecl-block-multi-file.c:9:20:    int extern file_var
 * check-error-end
 */
