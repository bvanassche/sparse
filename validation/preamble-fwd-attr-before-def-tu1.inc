struct __attribute__((designated_init)) S;
struct S {
	int x;
};

union __attribute__((transparent_union)) U;
union U {
	int a;
	long *p;
};

enum __attribute__((aligned(16))) E : unsigned char;
enum E : unsigned char {
	E_A = 1,
};
