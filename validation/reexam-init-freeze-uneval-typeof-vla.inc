enum e_tv : unsigned char;
struct box_tv { char pad; enum e_tv e; };

static inline int unused_typeof_vla(int n)
{
	return (int)_Alignof(__typeof__(int[((struct box_tv){ .pad = 1, .e = (enum e_tv)2 }).e + n]));
}
