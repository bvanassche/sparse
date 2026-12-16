struct Tag;
extern struct Tag g_t;
union UTag;
extern union UTag g_u;

int g_nd_obj = 0;
int g_u_nd_obj = 0;

static inline int probe_tag(int local_y)
{
	extern typeof(__builtin_choose_expr(
		sizeof(local_y) > 0 && __builtin_has_attribute(g_t, noderef),
		(long)0, (int)0)) g_nd_obj;
	return (int)sizeof(g_nd_obj);
}

static inline int probe_utag(int local_y)
{
	extern typeof(__builtin_choose_expr(
		sizeof(local_y) > 0 && __builtin_has_attribute(g_u, noderef),
		(long)0, (int)0)) g_u_nd_obj;
	return (int)sizeof(g_u_nd_obj);
}
