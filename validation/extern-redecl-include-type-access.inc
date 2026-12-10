static inline int helper1(void)
{
	int *p = 1;
	return (int)(long)p;
}
extern typeof(&helper1) fp1;
extern typeof(&helper1) fp1;

static inline int helper2(void)
{
	int *p = 2;
	return (int)(long)p;
}
extern int arr2[sizeof(&helper2)];
extern int arr2[sizeof(&helper2)];

static inline int helper3(void)
{
	int *p = 3;
	return (int)(long)p;
}
struct s3 {
	int a[sizeof(&helper3)];
};
extern struct s3 sv3;
extern struct s3 sv3;

static inline int helper4(void)
{
	int *p = 4;
	return (int)(long)p;
}
typedef typeof(&helper4) fp4_t;
extern fp4_t fp4;
extern fp4_t fp4;

static inline int helper5(void)
{
	int *p = 5;
	return (int)(long)p;
}
extern typeof(&helper5) fp5;

static inline int helper_a(void)
{
	int *p = 6;
	return (int)(long)p;
}
extern inline int fa(int (*)[sizeof(&helper_a)]);
static inline int (*get_fa(void))(int (*)[8])
{
	return fa;
}
extern inline int fa(int (*)[8]);

static inline int helper_b(void)
{
	int *p = 7;
	return (int)(long)p;
}
extern inline int fb(int a[sizeof(&helper_b)]);
static inline void *get_fb(void)
{
	return fb;
}
extern inline int fb(int *a);

static inline int unused_helper(void)
{
	int *p = 9;
	return (int)(long)p;
}
static inline int unused_redecl(void)
{
	int (*q)(void) = unused_helper;
	return q();
}
static inline int unused_redecl(void);
