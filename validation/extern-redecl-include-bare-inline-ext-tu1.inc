/* Same-TU duplicate extern for preamble bare-inline is valid C99/C11. */
extern int f_ext(void);
extern int f_ext(void);

extern int f_plain(void);
extern int f_def(void);
extern int f_use(void);
extern int f_blk(void);

extern inline int f_ext_inl(void);
extern inline int f_ext_inl(void);

extern inline int f_ext_inl_blk(void);

int tu1_static_user(void)
{
	return f_static();
}
