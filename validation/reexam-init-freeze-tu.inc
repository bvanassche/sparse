enum late_e : unsigned char;

struct box {
	char pad;
	enum late_e e;
	char c1, c2;
	char x;
};

struct box_copy {
	char pad;
	enum late_e e;
};

extern struct box_copy g_ext_copy;
