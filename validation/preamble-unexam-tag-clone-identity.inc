#define __bitwise __attribute__((bitwise))

struct Other {
	int y;
};

struct S;
typedef typeof(sizeof(struct S *) ? 0U : 0U) __bitwise bw_t;

struct D;
struct Wrap {
	struct Other o;
	int a[sizeof(struct D *) ? 1 : 2];
};
typedef struct Wrap S_t;
