#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef unsigned int be32_post __bitwise;

static be32_post td_a;
static be32_post td_b;

static int v_gnu __bitwise;
static int v_c23 [[gnu::bitwise]];
static int (__bitwise v_paren);
static int v_c1, __bitwise v_c2;
static int v_c3, v_c4 __bitwise;
static typeof(0u) v_typeof_gnu __bitwise;
static int deferred_base;
static typeof(deferred_base) v_typeof_defer __bitwise;
static unsigned int v_mode_bw __attribute__((mode(HI), bitwise));
static typeof(0u) v_typeof_mode_bw __attribute__((mode(HI), bitwise));

struct s_members {
	int m_gnu __bitwise;
	int m_c23 [[gnu::bitwise]];
	int (__bitwise m_paren);
	int m_c1, m_c2 __bitwise;
};

static void fn_param_gnu(int x __bitwise)
{
	(void)x;
}

static void fn_param_c23(int x [[gnu::bitwise]])
{
	(void)x;
}

typedef typeof(0u) td_typeof_mode_bw __attribute__((mode(HI), bitwise));

static void fn_param_mode_bw(unsigned int x __attribute__((mode(HI), bitwise)))
{
	(void)x;
}

static void test(int plain, unsigned short plain_u16)
{
	struct s_members s = { 0 };
	td_typeof_mode_bw td_mode_v = 0;

	/* Negative control: same post-declarator typedef across declarations */
	td_a = td_b;
	td_a = plain;

	/* Negative control: plain declarators in comma lists stay plain */
	v_c1 = plain;
	v_c3 = plain;
	s.m_c1 = plain;

	/* Post-declarator, C23, parenthesized, comma, and typeof vars */
	v_gnu = plain;
	v_c23 = plain;
	v_paren = plain;
	v_c2 = plain;
	v_c4 = plain;
	v_typeof_gnu = plain;
	v_typeof_defer = plain;

	/* Post-declarator mode(HI) + bitwise fouls below int width */
	v_mode_bw = plain;
	v_typeof_mode_bw = plain;
	plain_u16 = ~v_mode_bw;
	plain_u16 = ~v_typeof_mode_bw;
	(void)plain_u16;
	td_mode_v = 1;
	(void)td_mode_v;
	fn_param_mode_bw(1);

	/* Struct members & parameters */
	s.m_gnu = plain;
	s.m_c23 = plain;
	s.m_paren = plain;
	s.m_c2 = plain;
	fn_param_gnu(plain);
	fn_param_c23(plain);
}

/*
 * check-name: bitwise-declarator-attr
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-declarator-attr.c:51:14: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:51:14:    expected restricted be32_post static [assigned] [toplevel] [usertype] td_a
bitwise-declarator-attr.c:51:14:    got int plain
bitwise-declarator-attr.c:59:15: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:59:15:    expected restricted int static [toplevel] v_gnu
bitwise-declarator-attr.c:59:15:    got int plain
bitwise-declarator-attr.c:60:15: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:60:15:    expected restricted int static [toplevel] v_c23
bitwise-declarator-attr.c:60:15:    got int plain
bitwise-declarator-attr.c:61:17: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:61:17:    expected restricted int static [toplevel] v_paren
bitwise-declarator-attr.c:61:17:    got int plain
bitwise-declarator-attr.c:62:14: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:62:14:    expected restricted int static [toplevel] v_c2
bitwise-declarator-attr.c:62:14:    got int plain
bitwise-declarator-attr.c:63:14: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:63:14:    expected restricted int static [toplevel] v_c4
bitwise-declarator-attr.c:63:14:    got int plain
bitwise-declarator-attr.c:64:22: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:64:22:    expected restricted unsigned int static [toplevel] v_typeof_gnu
bitwise-declarator-attr.c:64:22:    got int plain
bitwise-declarator-attr.c:65:24: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:65:24:    expected restricted int static [toplevel] v_typeof_defer
bitwise-declarator-attr.c:65:24:    got int plain
bitwise-declarator-attr.c:68:19: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:68:19:    expected restricted unsigned short static [toplevel] v_mode_bw
bitwise-declarator-attr.c:68:19:    got int plain
bitwise-declarator-attr.c:69:26: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:69:26:    expected restricted unsigned short static [toplevel] v_typeof_mode_bw
bitwise-declarator-attr.c:69:26:    got int plain
bitwise-declarator-attr.c:70:19: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:70:19:    expected unsigned short plain_u16
bitwise-declarator-attr.c:70:19:    got fouled restricted unsigned short
bitwise-declarator-attr.c:71:19: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:71:19:    expected unsigned short plain_u16
bitwise-declarator-attr.c:71:19:    got fouled restricted unsigned short
bitwise-declarator-attr.c:73:19: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:73:19:    expected restricted td_typeof_mode_bw [usertype] td_mode_v
bitwise-declarator-attr.c:73:19:    got int
bitwise-declarator-attr.c:75:26: warning: incorrect type in argument 1 (different base types)
bitwise-declarator-attr.c:75:26:    expected restricted unsigned short x
bitwise-declarator-attr.c:75:26:    got int
bitwise-declarator-attr.c:78:17: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:78:17:    expected restricted int m_gnu
bitwise-declarator-attr.c:78:17:    got int plain
bitwise-declarator-attr.c:79:17: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:79:17:    expected restricted int m_c23
bitwise-declarator-attr.c:79:17:    got int plain
bitwise-declarator-attr.c:80:19: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:80:19:    expected restricted int m_paren
bitwise-declarator-attr.c:80:19:    got int plain
bitwise-declarator-attr.c:81:16: warning: incorrect type in assignment (different base types)
bitwise-declarator-attr.c:81:16:    expected restricted int m_c2
bitwise-declarator-attr.c:81:16:    got int plain
bitwise-declarator-attr.c:82:22: warning: incorrect type in argument 1 (different base types)
bitwise-declarator-attr.c:82:22:    expected restricted int x
bitwise-declarator-attr.c:82:22:    got int plain
bitwise-declarator-attr.c:83:22: warning: incorrect type in argument 1 (different base types)
bitwise-declarator-attr.c:83:22:    expected restricted int x
bitwise-declarator-attr.c:83:22:    got int plain
 * check-error-end
 */
