struct fwd_s;
extern struct fwd_s g_fwd;
struct fwd_s *get_g_fwd(void)
{
	return &g_fwd;
}

struct fwd_node;
extern struct fwd_node g_node;
struct fwd_node *get_g_node(void)
{
	return &g_node;
}

struct still_opaque;
extern struct still_opaque g_opaque;
struct still_opaque *get_g_opaque(void)
{
	return &g_opaque;
}

union fwd_u;
extern union fwd_u g_u;
union fwd_u *p_u = &g_u;
