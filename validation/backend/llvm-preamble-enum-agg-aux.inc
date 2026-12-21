enum E;
struct S {
	enum E x;
	int y;
};
union U {
	enum E x;
	int y;
};
struct SA {
	enum E a[2];
};

void take_s(struct S s);
typedef void (*fn_s_t)(struct S);
fn_s_t f0 = take_s;
struct SA *pSA = (void *)0;
union U *pU = (void *)0;
