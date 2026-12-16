/* TU1: pre-tag after cached clone, and post-tag before enum E change */
struct S_pre *p_pre;
struct __attribute__((designated_init)) S_pre a_pre = { 1 };

union U_pre *pu_pre;
union __attribute__((transparent_union)) U_pre;
void take_upre(union U_pre u);
void call_upre(unsigned short *p)
{
	take_upre(p);
}

struct S_post __attribute__((designated_init)) b_post;
union U_post __attribute__((transparent_union)) ub_post;
_Static_assert(sizeof(b_post) == 2, "S_post before align");
_Static_assert(sizeof(ub_post) == sizeof(unsigned short *), "U_post before align");

enum __attribute__((aligned(16))) E : unsigned short;

struct S_post c_post = { 1 };
_Static_assert(sizeof(c_post) == 16, "S_post after align");

void take_upost(union U_post u);
void call_upost(unsigned short *p)
{
	take_upost(p);
}
