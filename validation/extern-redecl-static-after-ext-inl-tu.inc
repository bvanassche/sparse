inline int f_same_tu(void)
{
	return 1;
}

inline int f_cross_tu_iso(void)
{
	return 1;
}

extern inline int f_pre_ext(int x) { return x; }
extern inline int f_pre_decl(int x);
inline __attribute__((gnu_inline)) int f_pre_gi(int x) { return x; }
extern inline __attribute__((gnu_inline)) int f_pre_kgi(int x) { return x; }
inline int f_pre_bare(int x) { return x; }
