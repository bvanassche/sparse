#define __bitwise __attribute__((bitwise))

struct fwd11;
struct di11 {
	int a;
	int b;
};
enum E11 : int;

static inline typeof(((struct fwd11 *)0)->x) *get11(void)
{
	return 0;
}

static inline int sz11(void)
{
	static typeof(*get11()) sx;

	return sizeof(sx);
}

static inline int mut11(void)
{
	static struct di11 s = { 1, 2 };
	static enum E11 ev = (enum E11)1;

	return s.a + (int)ev;
}
