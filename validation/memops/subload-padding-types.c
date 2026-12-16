struct SB50 {
	int a;
	_BitInt(50) b;
};

union U_SB50 {
	struct SB50 s;
	struct {
		unsigned int a;
		unsigned int pad;
		unsigned short lo[3];
		unsigned short hi;
	} r;
};

static unsigned int sb50_pad(unsigned int v)
{
	union U_SB50 src = { .r = { .pad = v } }, u;

	u.s = src.s;
	return u.r.pad;
}

static unsigned short sb50_bi_hi(unsigned short v)
{
	union U_SB50 src = { .r = { .hi = v } }, u;

	u.s = src.s;
	return u.r.hi;
}

union U_BI50 {
	_BitInt(50) b;
	struct {
		unsigned short w[4];
	} r;
};

static unsigned short bi50_pun(unsigned short v)
{
	union U_BI50 src = { .r = { .w = { 0, 0, 0, v } } }, u;

	u.b = src.b;
	return u.r.w[3];
}

union U_LD {
	long double ld;
	struct {
		unsigned short w[8];
	} r;
};

static unsigned short ld_b10(unsigned short v)
{
	union U_LD src = { .r = { .w = { 0, 0, 0, 0, 0, v, 0, 0 } } }, u;

	u.ld = src.ld;
	return u.r.w[5];
}

struct MultiLD {
	int a;
	long double d;
};

union U_MLD {
	struct MultiLD s;
	struct {
		unsigned short w[16];
	} r;
};

static unsigned short multi_ld_b10(unsigned short v)
{
	union U_MLD src = { .r = { .w = { [13] = v } } }, u;

	u.s = src.s;
	return u.r.w[13];
}

struct SBool {
	int pad;
	_Bool b;
};

union U_SBool {
	struct SBool s;
	struct {
		int pad;
		unsigned char c;
	} r;
};

static unsigned char sbool_pun(unsigned char v)
{
	union U_SBool src = { .r = { .c = v } }, u;

	u.s = src.s;
	return u.r.c;
}

struct Inner {
	int x, y;
};

struct Outer {
	int pad;
	struct Inner in;
};

static _BitInt(50) sb50_valid_b(_BitInt(50) v)
{
	struct SB50 src_ok = { .b = v }, dst_ok;

	dst_ok = src_ok;
	return dst_ok.b;
}

static long double multi_ld_valid(long double d)
{
	struct MultiLD src_ok = { .d = d }, dst_ok;

	dst_ok = src_ok;
	return dst_ok.d;
}

static struct Inner outer_substruct_ok(struct Inner v)
{
	struct Outer src_ok = { .in = v }, dst_ok;

	dst_ok = src_ok;
	return dst_ok.in;
}

/*
 * check-name: memops sub-load type and padding preservation
 * check-command: test-linearize --arch=x86_64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: load\\.32.*4\\[u\\]
 * check-output-contains: load\\.16.*14\\[u\\]
 * check-output-contains: load\\.16.*6\\[u\\]
 * check-output-contains: load\\.16.*10\\[u\\]
 * check-output-contains: load\\.16.*26\\[u\\]
 * check-output-contains: load\\.8.*4\\[u\\]
 * check-output-excludes: src_ok
 * check-output-excludes: dst_ok
 */
