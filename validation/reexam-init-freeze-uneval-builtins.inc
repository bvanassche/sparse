enum e_bcp : unsigned char;
struct box_bcp { char pad; enum e_bcp e; };
typedef char td_bcp[__builtin_constant_p(((struct box_bcp){ .pad = 1, .e = (enum e_bcp)2 }).e) + 1];

enum e_bce : unsigned char;
struct box_bce { char pad; enum e_bce e; };
typedef char td_bce[__builtin_choose_expr(0, ((struct box_bce){ .pad = 1, .e = (enum e_bce)2 }).pad, 1)];

enum e_bsp : unsigned char;
struct box_bsp { char pad; enum e_bsp e; };
typedef char td_bsp[__builtin_safe_p(((struct box_bsp){ .pad = 1, .e = (enum e_bsp)2 }).e) + 1];

enum e_bos : unsigned char;
struct box_bos { char pad; enum e_bos e; };
typedef char td_bos[__builtin_object_size(&((struct box_bos){ .pad = 1, .e = (enum e_bos)2 }), 0) ? 1 : 2];

enum e_cauto : unsigned char;
struct box_cauto { char pad; enum e_cauto e; };
static const auto g_bcp_cauto = __builtin_constant_p(((struct box_cauto){ .pad = 1 }).e);

enum e_ce : unsigned char;
struct box_ce { char pad; enum e_ce e; };
static constexpr int g_bcp_ce = __builtin_constant_p(((struct box_ce){ .pad = 1 }).e);
static constexpr int g_bcp_ce2 = __builtin_constant_p(((struct box_ce){ .pad = 1, .e = (enum e_ce)2 }).e);
