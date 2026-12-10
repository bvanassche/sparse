inline __attribute__((gnu_inline)) int gi_dup(void)
{
	return 1;
}

inline __attribute__((gnu_inline)) int gi_vs_norm(void)
{
	return 1;
}

int norm_vs_gi(void)
{
	return 1;
}

inline __attribute__((gnu_inline)) int gi_type(void)
{
	return 1;
}

/* Inline-only extern inline __attribute__((gnu_inline)) must stay isolated. */
extern inline __attribute__((gnu_inline)) int gi_ok_both(void)
{
	return 1;
}

extern inline __attribute__((gnu_inline)) int gi_ok_ext_after(void)
{
	return 1;
}
extern int gi_ok_ext_after(void);

extern int gi_ok_ext_before(void);
extern inline __attribute__((gnu_inline)) int gi_ok_ext_before(void)
{
	return 1;
}

/* Split gnu_inline promotion across declaration and definition in same TU. */
inline __attribute__((gnu_inline)) int gi_split_before(void);
extern inline __attribute__((gnu_inline)) int gi_split_before(void)
{
	return 1;
}

extern inline __attribute__((gnu_inline)) int gi_split_after(void)
{
	return 1;
}
inline __attribute__((gnu_inline)) int gi_split_after(void);

int gi_split_before_rev(void)
{
	return 1;
}

int gi_split_after_rev(void)
{
	return 1;
}

inline __attribute__((gnu_inline)) int gi_decl_bare_def(void);
inline int gi_decl_bare_def(void)
{
	return 1;
}

/* A gnu_inline declaration in TU1 without a definition must not promote TU2. */
inline __attribute__((gnu_inline)) int gi_no_inherit(void);
