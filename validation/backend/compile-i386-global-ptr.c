/*
 * Global pointers and pointer-sized integers initialized from the address of
 * another emitted global symbol (with optional address-preserving casts and
 * constant byte offsets, including commuted constant + address, self/mutual
 * pointer references, and extreme unsigned offsets wrapped to 32-bit) must
 * emit .data/.long storage and be mutated in place rather than in a
 * per-function stack temporary.
 * Narrowing/floating-point casts and pointers to non-emitted globals must not
 * emit invalid .long relocations. Pointers to floating-point globals, which
 * are emitted, must be emitted.
 */
int gx = 10;
int gy = 20;
int g_arr[4] = { 1, 2, 3, 4 };
int *gp = &gx;
int *gp_off = &g_arr[2];
int *gp_comm = (int *)(4 + (unsigned long)&gx);
int *gp_wrap1 = (int *)((unsigned long long)&gx - 0x8000000000000000ULL);
int *gp_wrap2 = (int *)(((unsigned long long)&gx + 0x7fffffffffffffffULL) + 1ULL);
void *gp_self = &gp_self;
extern void *gp_mut_b;
void *gp_mut_a = &gp_mut_b;
void *gp_mut_b = &gp_mut_a;
void *gp_bi32 = (void *)(unsigned long)(unsigned _BitInt(32))(unsigned long)&gx;
extern int ext_def;
int *gp_ext_def = &ext_def;
int ext_def = 7;
char *ps_str = "hello";
char **pps_str = &ps_str;
extern char *fwd_s;
void *p_fwd_s = &fwd_s;
char *fwd_s = "world";

/* Must NOT emit .long relocations (narrowing/FP casts or non-emitted targets) */
int *gp_narrow16 = (int *)(unsigned short)(unsigned long)&gx;
int *gp_narrow8 = (int *)(unsigned char)(unsigned long)&gx;
void *gp_bi17 = (void *)(unsigned long)(unsigned _BitInt(17))(unsigned long)&gx;
void *gp_bi24 = (void *)(unsigned long)(unsigned _BitInt(24))(unsigned long)&gx;
void *gp_bi31 = (void *)(unsigned long)(unsigned _BitInt(31))(unsigned long)&gx;
int *gp_fpcast = (int *)(double)(unsigned long)&gx;
unsigned long gaddr_nonunit = (unsigned long)&gx;
unsigned long *pgaddr_nonunit = &gaddr_nonunit;
unsigned short gaddr_short = (unsigned short)(unsigned long)&gx;
unsigned short *pgaddr_short = &gaddr_short;
double gd_nonunit = 1.0;
double *pgd_nonunit = &gd_nonunit;
extern double fwd_d;
void *p_fwd_d = &fwd_d;
double fwd_d = 1.5;
double prev_d = 1.5;
extern double prev_d;
void *p_prev_d = &prev_d;
static double prev_sd = 2.5;
extern double prev_sd;
void *p_prev_sd = &prev_sd;
void *prev_narrow = (void *)(unsigned short)(unsigned long)&gx;
extern void *prev_narrow;
void *p_prev_narrow = &prev_narrow;
enum gp_enum { GPE_A = 1 };
enum gp_enum g_gp_enum = GPE_A;
void *p_gp_enum = &g_gp_enum;

/* Tentative + initialized global pointer / target must not emit duplicate .comm */
int *gp_tent;
int *gp_tent = &gx;
int *gp_tent2 = &gx;
int *gp_tent2;
int g_tent_target;
int *gp_tent_t = &g_tent_target;
int g_tent_target = 55;

void set_gp(int *q)
{
	gp = q;
}

int *get_gp(void)
{
	return gp;
}

int *get_gp_off(void)
{
	return gp_off;
}

int *get_gp_comm(void)
{
	return gp_comm;
}

static inline int *inl_local_ptr(void)
{
	static int *lp = &gx;
	return lp;
}

int *use_local_ptr(int c)
{
	if (c)
		inl_local_ptr();
	return inl_local_ptr();
}

int long_sym_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa_end = 42;

int use_long_local_ptr(void)
{
	static int *lp_long = &long_sym_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa_end;
	return *lp_long;
}

unsigned long get_ls_addr(void)
{
	static unsigned long ls = (unsigned long)&gx;
	return ls;
}

/*
 * check-name: compile-i386-global-ptr
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^gp:
 * check-output-pattern(9): \\.long[[:space:]]*gx$
 * check-output-contains: ^gp_off:
 * check-output-contains: \\.long[[:space:]]*g_arr+8$
 * check-output-contains: ^gp_comm:
 * check-output-contains: \\.long[[:space:]]*gx+4$
 * check-output-contains: ^gp_wrap1:
 * check-output-contains: ^gp_wrap2:
 * check-output-contains: ^gp_self:
 * check-output-contains: \\.long[[:space:]]*gp_self$
 * check-output-contains: ^gp_mut_a:
 * check-output-contains: \\.long[[:space:]]*gp_mut_b$
 * check-output-contains: ^gp_mut_b:
 * check-output-contains: \\.long[[:space:]]*gp_mut_a$
 * check-output-contains: ^gp_bi32:
 * check-output-contains: ^gp_ext_def:
 * check-output-contains: \\.long[[:space:]]*ext_def$
 * check-output-contains: ^ps_str:
 * check-output-contains: ^pps_str:
 * check-output-contains: \\.long[[:space:]]*ps_str$
 * check-output-contains: ^p_fwd_s:
 * check-output-contains: \\.long[[:space:]]*fwd_s$
 * check-output-contains: ^fwd_s:
 * check-output-excludes: ^gp_narrow16:
 * check-output-excludes: ^gp_narrow8:
 * check-output-excludes: ^gp_bi17:
 * check-output-excludes: ^gp_bi24:
 * check-output-excludes: ^gp_bi31:
 * check-output-excludes: ^gp_fpcast:
 * check-output-contains: ^gaddr_nonunit:
 * check-output-contains: ^pgaddr_nonunit:
 * check-output-contains: \\.long[[:space:]]*gaddr_nonunit$
 * check-output-excludes: ^pgaddr_short:
 * check-output-contains: ^pgd_nonunit:
 * check-output-contains: \\.long[[:space:]]*gd_nonunit$
 * check-output-contains: ^gd_nonunit:
 * check-output-contains: ^p_fwd_d:
 * check-output-contains: \\.long[[:space:]]*fwd_d$
 * check-output-contains: ^fwd_d:
 * check-output-contains: ^p_prev_d:
 * check-output-contains: \\.long[[:space:]]*prev_d$
 * check-output-contains: ^prev_d:
 * check-output-contains: ^p_prev_sd:
 * check-output-contains: \\.long[[:space:]]*prev_sd$
 * check-output-contains: ^prev_sd:
 * check-output-excludes: ^p_prev_narrow:
 * check-output-contains: ^p_gp_enum:
 * check-output-contains: \\.long[[:space:]]*g_gp_enum$
 * check-output-contains: ^gp_tent:
 * check-output-contains: ^gp_tent2:
 * check-output-contains: ^gp_tent_t:
 * check-output-contains: \\.long[[:space:]]*g_tent_target$
 * check-output-excludes: \\.comm[[:space:]]*gp_tent,
 * check-output-excludes: \\.comm[[:space:]]*gp_tent2,
 * check-output-excludes: \\.comm[[:space:]]*g_tent_target,
 * check-output-contains: movl[[:space:]]*%eax, gp
 * check-output-contains: movl[[:space:]]*gp, %eax
 * check-output-contains: movl[[:space:]]*gp_off, %eax
 * check-output-contains: movl[[:space:]]*gp_comm, %eax
 * check-output-contains: \\.long[[:space:]]*long_sym_a*_end$
 */
