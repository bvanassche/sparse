enum e_tag;
struct tag_box {
	unsigned char pad;
	enum e_tag v;
};

static inline unsigned long box_off(void)
{
	return __builtin_offsetof(struct tag_box, v) +
	       ((const struct tag_box *)&(static struct tag_box){ .pad = 1 })->pad;
}
