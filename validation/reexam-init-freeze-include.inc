enum late_e : unsigned char;

struct box {
	char pad;
	enum late_e e;
	char c1, c2;
	char x;
};

static const struct box g_sb = {
	.pad = 1, .e = 4, .c1 = 2, .c2 = 3, .x = 99
};
