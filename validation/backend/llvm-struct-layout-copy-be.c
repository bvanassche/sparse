struct __attribute__((packed)) P {
	char c;
	int x;
};

struct fal_s {
	char a;
	int b __attribute__((aligned(16)));
};

struct __attribute__((aligned(16))) S_over {
	char a;
};

typedef long long __attribute__((aligned(4))) compat_s64;
struct compat_box {
	char c;
	compat_s64 x;
};

struct outer_fal {
	char z;
	struct fal_s f;
};

struct P gp = {};

void copy_p(struct P *d, struct P *s)
{
	*d = *s;
}

int sz_p(void)
{
	return sizeof(struct P);
}

void copy_a(struct fal_s *d, struct fal_s *s)
{
	*d = *s;
}

int sz_a(void)
{
	return sizeof(struct fal_s);
}

void copy_over(struct S_over *d, struct S_over *s)
{
	*d = *s;
}

void copy_compat(struct compat_box *d, struct compat_box *s)
{
	*d = *s;
}

void copy_outer(struct outer_fal *d, struct outer_fal *s)
{
	*d = *s;
}

struct fal_s af[2];

/*
 * check-name: llvm-struct-layout-copy-be
 * check-command: sparse-llvm-dis --arch=ppc64 -mbig-endian -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: %struct\\.P = type { \\[5 x i8\\] }
 * check-output-contains: %struct\\.fal_s = type { \\[32 x i8\\] }
 * check-output-contains: %struct\\.S_over = type { \\[16 x i8\\] }
 * check-output-contains: %struct\\.compat_box = type { \\[12 x i8\\] }
 * check-output-contains: %struct\\.outer_fal = type { \\[48 x i8\\] }
 * check-output-contains: load %struct\\.P,
 * check-output-contains: store %struct\\.P
 * check-output-contains: load %struct\\.fal_s,
 * check-output-contains: store %struct\\.fal_s
 * check-output-contains: ret i32 5
 * check-output-contains: ret i32 32
 */
