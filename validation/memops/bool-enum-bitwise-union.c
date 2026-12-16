enum eb : _Bool { EB0 = 0, EB1 = 1 };
typedef enum eb __attribute__((bitwise)) bw_eb;

struct S_bweb {
	int pad;
	bw_eb b;
};

struct Raw_bweb {
	int pad;
	unsigned char c;
};

union U_bweb {
	struct S_bweb s;
	struct Raw_bweb r;
};

unsigned char pun_via_bweb(unsigned char v)
{
	union U_bweb src = { .r = { 1, v } };
	union U_bweb dst;

	dst.s = src.s;
	return dst.r.c;
}

/*
 * check-name: memops-bool-enum-bitwise-union
 * check-command: test-linearize -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: load\\.8
 * check-output-excludes: ret\\.8.*%arg1
 */
