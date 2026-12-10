enum e_p1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
enum e_p3 : unsigned char { E3 = 1 } __attribute__((aligned(16)));
enum e_pa : unsigned char { EPA = 1 } __attribute__((aligned(16)));
enum e_pd : unsigned char { EPD = 1 } __attribute__((aligned(16)));

_Static_assert(sizeof(struct box_p1) == 2, "p1 must be frozen at 2");
_Static_assert(sizeof(struct box_p3) == 2, "p3 must be frozen at 2");
_Static_assert(sizeof(struct box_pa) == 32, "pa auto CL must not leak to TU2");
_Static_assert(sizeof(struct box_pd) == 32, "pd auto CL must not leak to TU2");

static void tu2_use_pm(void)
{
	auto x = sizeof(vla_m_t);
	auto y = sizeof(vla_m2_t);
	_Static_assert(sizeof(x) == sizeof(sizeof(int)), "sizeof vla_m_t");
	_Static_assert(sizeof(y) == sizeof(sizeof(int)), "sizeof vla_m2_t");
	(void)x;
	(void)y;
}

enum e_pm : unsigned char { EPM = 1 } __attribute__((aligned(16)));
_Static_assert(sizeof(struct box_pm) == 2, "shared typedef vla_freezes must survive TU1");
enum e_pm2 : unsigned char { EPM2 = 1 } __attribute__((aligned(16)));
_Static_assert(sizeof(struct box_pm2) == 2, "unprobed shared typedef vla_freezes must survive TU1");

/*
 * check-name: reexam-vla-param-freeze
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla -include ./reexam-vla-param-freeze.inc ./reexam-vla-param-freeze-tu1.inc $file
 */
