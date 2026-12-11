struct __attribute__((packed)) S24 {
	unsigned long long x : 24;
};

struct __attribute__((packed)) S40 {
	unsigned long long x : 40;
};

struct __attribute__((packed)) S48 {
	unsigned long long x : 48;
};

struct __attribute__((packed)) S56 {
	unsigned long long x : 56;
};

unsigned long long f24(struct S24 *p) { return p->x; }
unsigned long long f40(struct S40 *p) { return p->x; }
unsigned long long f48(struct S48 *p) { return p->x; }
unsigned long long f56(struct S56 *p) { return p->x; }

/*
 * check-name: llvm-bitfield-nonpow2
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: load i24,
 * check-output-pattern(4): ret i64
 */
