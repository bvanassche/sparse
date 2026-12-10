void tu1_block(void)
{
	extern int blk_var;
	extern int tu1_only_blk;
	extern int tu1_fn_def(void);

	(void)blk_var;
	(void)tu1_only_blk;
	(void)tu1_fn_def;
}

int tu1_fn_def(void)
{
	return 0;
}

extern int file_var;
extern int tu1_file_blk_def;
extern int tu1_file_blk_ext;
