/* Unevaluated compound literals and union casts in preamble and TU1. */
enum e_to_ext : unsigned char;
struct box_to_ext { char pad; enum e_to_ext e; };
extern typeof((struct box_to_ext){ .pad = 1, .e = (enum e_to_ext)2 }) g_to_ext;
extern struct box_to_ext g_to_ext;

enum e_sz : unsigned char;
struct box_sz { char pad; enum e_sz e; };
typedef char td_sz_t[sizeof((struct box_sz){ .pad = 1, .e = (enum e_sz)2 })];

enum e_al : unsigned char;
struct box_al { char pad; enum e_al e; };
typedef char td_al_t[_Alignof((struct box_al){ .pad = 1, .e = (enum e_al)2 })];

enum e_gen : unsigned char;
struct box_gen { char pad; enum e_gen e; };
typedef char td_gen_t[_Generic((struct box_gen){ .pad = 1, .e = (enum e_gen)2 },
			       struct box_gen: 1, default: 2)];

enum e_attr : unsigned char;
struct box_attr { char pad; enum e_attr e; };
typedef char td_attr_t[__builtin_has_attribute(
	((struct box_attr){ .pad = 1, .e = (enum e_attr)2 }), packed) + 1];

enum e_uc_to : unsigned char;
struct box_uc_to { char pad; enum e_uc_to e; };
union u_uc_to { struct box_uc_to b; char raw[2]; };
extern struct box_uc_to g_uc_b;
typedef typeof((union u_uc_to)g_uc_b) td_uc_to_t;

/*
 * Positive controls: evaluated objects triggered from inside sizeof() (or
 * _Generic's selected branch) must still freeze their aggregate layouts.
 */
enum e_ce : unsigned char;
struct box_ce { char pad; enum e_ce e; };
static constexpr struct box_ce g_ce = { .pad = 1, .e = (enum e_ce)2 };

enum e_auto : unsigned char;
struct box_auto { char pad; enum e_auto e; };
static auto g_auto = (struct box_auto){ .pad = 1, .e = (enum e_auto)2 };
