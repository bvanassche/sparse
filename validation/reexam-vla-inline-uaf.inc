enum e_vla_uaf : unsigned char;
struct box_vla_uaf { char pad; enum e_vla_uaf e; };

static inline int f_vla_uaf(int n)
{
	typedef int vla_t[((struct box_vla_uaf){ .pad = 1, .e = (enum e_vla_uaf)2 }).e + n];
	enum { P = _Alignof(vla_t) };
	vla_t a;
	return (int)sizeof(a) + P;
}

enum e_vla_stat : unsigned char;
struct box_vla_stat { char pad; enum e_vla_stat e; };

static inline int f_vla_stat(int n)
{
	int a[({
		static struct box_vla_stat sb = { .pad = 1, .e = (enum e_vla_stat)2 };
		sb.e + n;
	})];
	enum { P = _Alignof(a) };
	return P;
}
