struct S;
struct T {
	int a[sizeof(struct S *)];
};

constexpr int a[sizeof(struct S *)] = { 1 };
static struct S *p;
constexpr int b[sizeof(p)] = { 1 };
constexpr int c[_Alignof(struct S *)] = { 1 };
constexpr int (*q)[sizeof(struct S *)] = nullptr;
constexpr struct T t = { { 1 } };

static int f(void)
{
	return (constexpr int[sizeof(struct S *)]){ 1 }[0];
}

struct S {
	int x[10];
};

static_assert(sizeof(a) == sizeof(int) * sizeof(void *));
static_assert(sizeof(b) == sizeof(int) * sizeof(void *));
static_assert(sizeof(c) == sizeof(int) * _Alignof(void *));
static_assert(sizeof(*q) == sizeof(int) * sizeof(void *));
static_assert(sizeof(t.a) == sizeof(int) * sizeof(void *));

/*
 * check-name: c23-constexpr-reexam-array
 * check-command: sparse -std=c23 -Wno-decl $file
 */
