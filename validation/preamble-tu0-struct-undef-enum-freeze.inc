enum E : unsigned char;

struct S1 {
	typeof(enum E) m;
};
struct S1 g_s1;
struct S1 *gp1 = (void *)0;

struct S1_ptr {
	typeof(enum E) m;
};
struct S1_ptr *gp1_only = (void *)0;

struct S1_init {
	typeof(enum E) m;
};
struct S1_init g_s1_init = { 0 };

struct S2 {
	enum E m;
};
struct S2 g_s2;
struct S2 *gp2 = (void *)0;

struct S2_ptr {
	enum E m;
};
struct S2_ptr *gp2_only = (void *)0;

struct S2_init {
	enum E m;
};
struct S2_init g_s2_init = { 0 };

/* Control with unmodified enum E2 to verify struct identity is preserved. */
enum E2 : unsigned char;
struct S2_ctrl {
	enum E2 m;
};
struct S2_ctrl g_s2_ctrl;
struct S2_ctrl_init {
	enum E2 m;
};
struct S2_ctrl_init g_s2_ctrl_init = { 0 };

void pre_ctrl_identity(struct S2_ctrl x, struct S2_ctrl_init y)
{
	g_s2_ctrl = x;
	g_s2_ctrl_init = y;
}
