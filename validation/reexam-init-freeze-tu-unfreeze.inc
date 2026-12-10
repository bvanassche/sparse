enum late_e : unsigned char;

struct box {
	char pad;
	enum late_e e;
};

struct outer {
	char c;
	struct box b;
};

extern struct box g_arr[2];
extern struct outer g_o;
extern struct box g_b;
