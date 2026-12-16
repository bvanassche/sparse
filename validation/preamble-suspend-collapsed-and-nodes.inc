enum E : unsigned short;
typedef enum E __attribute__((bitwise)) bw_e;

struct Box {
	int y;
	enum E x;
};

char g_box[sizeof(struct Box)];
bw_e g_bw = 0;

static inline int check_tu0_box(void)
{
	extern char g_box[sizeof(struct Box)];
	return (int)sizeof(g_box);
}

static inline bw_e check_tu0_bw(void)
{
	extern bw_e g_bw;
	return g_bw;
}
