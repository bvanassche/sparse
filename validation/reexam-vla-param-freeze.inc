enum e_p1 : unsigned char;
struct box_p1 { char pad; enum e_p1 e; };

static inline void f_p1(int n, int a[({
	static struct box_p1 sb = { .pad = 1, .e = (enum e_p1)2 };
	sb.e + n;
})])
{
	enum { P = sizeof(a) };
	(void)P;
	(void)a;
}

enum e_p3 : unsigned char;
struct box_p3 { char pad; enum e_p3 e; };

static inline void f_p3(int n)
{
	typedef int vla_t[({
		static struct box_p3 sb = { .pad = 1, .e = (enum e_p3)2 };
		sb.e + n;
	})];
	enum { P = _Alignof(vla_t) };
	void inner(vla_t a) { (void)a; }
	(void)P;
	inner((void *)0);
}

enum e_pa : unsigned char;
struct box_pa { char pad; enum e_pa e; };

static inline void f_pa(int n, int a[((struct box_pa){ .pad = 1, .e = (enum e_pa)2 }).e + n])
{
	(void)a;
}

enum e_pd : unsigned char;
struct box_pd { char pad; enum e_pd e; };

static inline void f_pd(int n)
{
	typedef int vla_d_t[((struct box_pd){ .pad = 1, .e = (enum e_pd)2 }).e + n];
	enum { P = _Alignof(vla_d_t) };
	void inner(vla_d_t a) { (void)a; }
	(void)P;
	inner((void *)0);
}

enum e_pm : unsigned char;
struct box_pm { char pad; enum e_pm e; };
extern struct box_pm g_bpm;
extern int g_npm;
typedef int vla_m_t[(g_bpm, g_npm)];
enum { P_M = _Alignof(vla_m_t) };
static inline void use_pm(vla_m_t a)
{
	(void)a;
}

enum e_pm2 : unsigned char;
struct box_pm2 { char pad; enum e_pm2 e; };
extern struct box_pm2 g_bpm2;
extern int g_npm2;
typedef int vla_m2_t[(g_bpm2, g_npm2)];
static inline void use_pm2(vla_m2_t a)
{
	(void)a;
}
