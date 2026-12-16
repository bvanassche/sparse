struct s1 {
	char c;
	int __attribute__((aligned(2))) bf : 3;
};
static_assert(sizeof(struct s1) == 4 && _Alignof(struct s1) == 4, "s1");

struct s2 {
	char c;
	long long __attribute__((aligned(4))) bf : 3;
};
static_assert(sizeof(struct s2) == 8 && _Alignof(struct s2) == 8, "s2");

struct s3 {
	char c;
	int __attribute__((aligned(1))) bf : 3;
};
static_assert(sizeof(struct s3) == 4 && _Alignof(struct s3) == 4, "s3");

struct s4 {
	char c;
	int __attribute__((aligned(8))) bf : 3;
};
static_assert(sizeof(struct s4) == 16 && _Alignof(struct s4) == 8, "s4");

struct s5 {
	int a : 3;
	int __attribute__((aligned(2))) b : 3;
};
static_assert(sizeof(struct s5) == 4, "s5");

struct __attribute__((packed)) sp1 {
	char c;
	int __attribute__((aligned(2))) bf : 3;
};
static_assert(sizeof(struct sp1) == 4 && _Alignof(struct sp1) == 2, "sp1");

typedef int __attribute__((aligned(8))) a8_int_t;
typedef int __attribute__((aligned(16))) a16_int_t;
typedef unsigned int __attribute__((aligned(2))) a2_u32_t;

struct std1 {
	char c;
	a8_int_t bf : 3;
};
static_assert(sizeof(struct std1) == 16 && _Alignof(struct std1) == 8, "std1");

struct std2 {
	char c;
	a16_int_t bf : 3;
};
static_assert(sizeof(struct std2) == 32 && _Alignof(struct std2) == 16, "std2");

struct __attribute__((packed)) std3 {
	char c;
	a8_int_t bf : 3;
};
static_assert(sizeof(struct std3) == 2 && _Alignof(struct std3) == 1, "std3");

struct std4 {
	char c;
	a2_u32_t bf : 3;
};
static_assert(sizeof(struct std4) == 2 && _Alignof(struct std4) == 2, "std4");

static int get_s1_bf(struct s1 *p)
{
	return p->bf;
}

static int get_sz_s1(void)
{
	return sizeof(struct s1) == 4 && sizeof(struct sp1) == 4 &&
	       sizeof(struct std1) == 16 && sizeof(struct std2) == 32 &&
	       sizeof(struct std3) == 2 && sizeof(struct std4) == 2;
}

/*
 * check-name: bitfield-aligned-layout
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: 4\\[%arg1\\]
 * check-output-contains: ret\\.32 *\\$1$
 */
