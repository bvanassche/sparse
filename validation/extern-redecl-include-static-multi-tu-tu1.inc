inline int f_d5a(int x)
{
	return x + 1;
}

inline int f_v10(int x)
{
	return x + 1;
}
int f_v10(int x);

static int f_stat_def(int x)
{
	return x + 1;
}

/* File-scope static followed by extern keeps internal linkage (no TU leak). */
static int f_c5(int x);
extern int f_c5();
int (*fp_c5_tu1)(int) = f_c5;

int f_ext_dup(int x)
{
	return x + 1;
}
