enum E;
enum E ea[2];
enum E g_e;
struct S {
	enum E x;
	int y;
} def_s;
union U {
	enum E x;
	int y;
} def_u;

static enum E sea[2];
static enum E sg_e;
static struct S sdef_s;
static union U sdef_u;

extern enum E ext_e;
extern enum E ext_ea[2];
enum E *pe = &ext_e;
enum E *pea = ext_ea;
