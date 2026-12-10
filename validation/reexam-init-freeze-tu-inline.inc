enum e_loc : unsigned char;
struct box_loc { char pad; enum e_loc e; };
static inline int use_loc(void)
{
	struct box_loc b = { .pad = 1, .e = (enum e_loc)2 };
	return b.pad;
}

enum e_cl : unsigned char;
struct box_cl { char pad; enum e_cl e; };
static inline int use_cl(void)
{
	return ((struct box_cl){ .pad = 1, .e = (enum e_cl)2 }).pad;
}

enum e_scl : unsigned char;
struct box_scl { char pad; enum e_scl e; };
static inline int use_scl(void)
{
	return ((static const struct box_scl){ .pad = 1, .e = (enum e_scl)2 }).pad;
}

enum e_uc : unsigned char;
struct box_uc { char pad; enum e_uc e; };
union u_uc { struct box_uc b; char raw[2]; };
static inline int use_uc(struct box_uc x)
{
	return ((union u_uc)x).b.pad;
}

enum e_uc_to : unsigned char;
struct box_uc_to { char pad; enum e_uc_to e; };
union u_uc_to { struct box_uc_to b; char raw[2]; };
extern union u_uc_to g_u_to;
static inline int use_uc_to(struct box_uc_to x)
{
	return ((typeof(g_u_to))x).b.pad;
}

enum e_uc_tou : unsigned char;
struct box_uc_tou { char pad; enum e_uc_tou e; };
union u_uc_tou { struct box_uc_tou b; char raw[2]; };
extern const union u_uc_tou g_u_tou;
static inline int use_uc_tou(struct box_uc_tou x)
{
	return ((typeof_unqual(g_u_tou))x).b.pad;
}

enum e_uc_tdto : unsigned char;
struct box_uc_tdto { char pad; enum e_uc_tdto e; };
union u_uc_tdto { struct box_uc_tdto b; char raw[2]; };
extern union u_uc_tdto g_u_tdto;
typedef typeof(g_u_tdto) u_uc_tdto_t;
static inline int use_uc_tdto(struct box_uc_tdto x)
{
	return ((u_uc_tdto_t)x).b.pad;
}

enum e_uc_uninl : unsigned char;
struct box_uc_uninl { char pad; enum e_uc_uninl e; };
union u_uc_uninl { struct box_uc_uninl b; char raw[2]; };
extern union u_uc_uninl g_u_uninl;
static inline int use_uc_uninl(struct box_uc_uninl x)
{
	return ((typeof(g_u_uninl))x).b.pad;
}

enum e_uninl : unsigned char;
struct box_uninl { char pad; enum e_uninl e; };
static inline int use_uninl(void)
{
	struct box_uninl b = { .pad = 1, .e = (enum e_uninl)2 };
	return b.pad;
}

/*
 * Genuine static local in a preamble inline is NOT cloned across TUs, so its
 * layout freeze must remain permanent across TUs.
 */
enum e_stat : unsigned char;
struct box_stat { char pad; enum e_stat e; };
static inline int use_stat(void)
{
	static struct box_stat sb = { .pad = 1, .e = (enum e_stat)2 };
	return sb.pad;
}
