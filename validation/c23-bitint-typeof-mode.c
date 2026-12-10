/*
 * examine_typeof_helper() must clear MOD_BITINT and pre-mode MOD_SIGNEDNESS
 * when typeof_mode replaces the base type.
 */
_BitInt(17) *p_s;
extern int x;
extern typeof(*p_s) __attribute__((mode(SI))) x;
_Static_assert(_Generic(x, int: 1, default: 0), "signed SI");

unsigned _BitInt(17) *p_u;
extern unsigned int ux;
extern typeof(*p_u) __attribute__((mode(SI))) ux;
_Static_assert(_Generic(ux, unsigned int: 1, default: 0), "unsigned SI");

typedef typeof(*p_s) __attribute__((mode(QI))) qi_t;
_Static_assert(_Generic((qi_t)0, signed char: 1, default: 0), "signed QI");
typedef typeof(*p_u) __attribute__((mode(QI))) uqi_t;
_Static_assert(_Generic((uqi_t)0, unsigned char: 1, default: 0), "unsigned QI");
typedef qi_t __attribute__((bitwise)) bw_qi_t;
static bw_qi_t bw_v;
static int int_v;

static void check_bw(void)
{
	bw_v = int_v;
}

/*
 * check-name: c23-bitint-typeof-mode
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
c23-bitint-typeof-mode.c:25:14: warning: incorrect type in assignment (different base types)
c23-bitint-typeof-mode.c:25:14:    expected restricted bw_qi_t static [toplevel] [usertype] bw_v
c23-bitint-typeof-mode.c:25:14:    got int static [toplevel] int_v
 * check-error-end
 */
