enum ef : unsigned char;
struct box {
	char c;
	enum ef e;
};
extern struct box g;
extern struct box *gp;

static inline int check_sz(void)
{
	return 100 / ((int)sizeof(g) - 2);
}
static inline int check_sz(void);

static inline int check_type_sz(void)
{
	return 100 / ((int)sizeof(struct box) - 2);
}
static inline int check_type_sz(void);

static inline int check_al(void)
{
	return 100 / ((int)_Alignof(g) - 1);
}
static inline int check_al(void);

static inline int check_off(void)
{
	return 100 / ((int)__builtin_offsetof(struct box, e) - 1);
}
static inline int check_off(void);

static inline int check_ptr(void)
{
	return 100 / ((int)((char *)(gp + 1) - (char *)gp) - 2);
}
static inline int check_ptr(void);

static inline int check_ool(void)
{
	return 100 / ((int)sizeof(g) - 2);
}
static inline int (*wrap_ool(void))(void)
{
	return check_ool;
}
static inline int check_ool(void);
