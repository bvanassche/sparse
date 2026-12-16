#define __bitwise __attribute__((bitwise))
enum E : unsigned short;
typedef enum E __bitwise bw_e_t;
static bw_e_t g_v;

static inline void fn_pre(void)
{
	bw_e_t *p = &g_v;

	(void)(bw_e_t *)&g_v;
	(void)(typeof(&g_v))p;
}
