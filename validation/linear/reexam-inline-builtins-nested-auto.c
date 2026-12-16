enum e1 : unsigned char;
struct box1 {
	char pad;
	enum e1 e;
};
struct W {
	int val;
};

static inline int helper_bcp(void)
{
	auto a = 10 + __builtin_constant_p(__builtin_constant_p(((struct box1){ .pad = 1, .e = (enum e1)2 }).e));
	auto b = ((struct W){ .val = 10 + __builtin_constant_p(__builtin_constant_p(((struct box1){ .pad = 1, .e = (enum e1)2 }).e)) }).val;
	_Static_assert(sizeof(a) == sizeof(int), "a int");
	return a + b;
}

enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));

int main_call(void)
{
	return helper_bcp();
}

/*
 * check-name: re-evaluate cloned nested unevaluated builtin calls
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\.32 *\$22
 * check-output-excludes: add\.
 */
