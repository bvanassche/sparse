static inline void inc_helper_block_only(void)
{
	extern int foo_blk(void);
	(void)foo_blk;
}

static inline void inc_helper_block_first(void)
{
	extern int bar_bf(void);
	(void)bar_bf;
}
extern int bar_bf(void);

extern int baz_fb(void);
static inline void inc_helper_file_first(void)
{
	extern int baz_fb(void);
	(void)baz_fb;
}

static inline void inc_helper_def_first(void)
{
	extern int qux_df(void);
	(void)qux_df;
}

static inline void inc_helper_dup_noninline(void)
{
	extern int dup_ni(void);
	(void)dup_ni;
}

extern int dup_self(void);
static inline void inc_helper_dup_self(void)
{
	extern int dup_self(void);
	(void)dup_self;
}
