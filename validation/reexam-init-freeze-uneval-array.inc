enum e_sz : unsigned char;
struct box_sz { char pad; enum e_sz e; };
typedef char td_sz[sizeof(int[((constexpr struct box_sz){ .pad = 1, .e = (enum e_sz)2 }).pad])];

enum e_al : unsigned char;
struct box_al { char pad; enum e_al e; };
typedef char td_al[_Alignof(int[((constexpr struct box_al){ .pad = 1, .e = (enum e_al)2 }).pad])];

enum e_tcp : unsigned char;
struct box_tcp { char pad; enum e_tcp e; };
typedef char td_tcp[__builtin_types_compatible_p(int[((constexpr struct box_tcp){ .pad = 1, .e = (enum e_tcp)2 }).pad], int[1]) + 1];

enum e_gen : unsigned char;
struct box_gen { char pad; enum e_gen e; };
typedef char td_gen[_Generic(0, int[((constexpr struct box_gen){ .pad = 1, .e = (enum e_gen)2 }).pad]: 1, default: 2)];
