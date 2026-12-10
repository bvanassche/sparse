/*
 * Scalar initializers containing unary (+, -, ~) or binary (+, -, *, &, |, ^,
 * <<, >>) operations or comparisons around unfolded >64-bit casts, and scalar
 * array initializers containing cast chains, expressions, designated offsets,
 * ranges, overlapping range overrides, and trailing zero padding must emit
 * exact .data storage.
 */
unsigned _BitInt(70) g_not = ~((unsigned _BitInt(70))-1);
unsigned _BitInt(70) g_not0 = ~(unsigned _BitInt(70))0;
unsigned _BitInt(70) g_neg = -((unsigned _BitInt(70))-1);
unsigned _BitInt(70) g_pos = +((unsigned _BitInt(70))-1);
unsigned _BitInt(70) g_add = ((unsigned _BitInt(70))-1) + 2;
unsigned _BitInt(70) g_sub = ((unsigned _BitInt(70))-1) - 5;
unsigned _BitInt(70) g_mul = ((unsigned _BitInt(70))3) * (((unsigned _BitInt(70))-1) + 2);
unsigned _BitInt(70) g_and = ((unsigned _BitInt(70))-1) & 0xff;
unsigned _BitInt(70) g_or  = ((unsigned _BitInt(70))0x10) | (((unsigned _BitInt(70))-1) & 0x05);
unsigned _BitInt(70) g_xor = ((unsigned _BitInt(70))-1) ^ 0x55;
unsigned _BitInt(70) g_shr = ((unsigned _BitInt(70))-1) >> 65;
signed _BitInt(70) g_sshr = ((signed _BitInt(70))1 << 69) >> 69;
int g_cmp_lt = ((unsigned _BitInt(70))-1) > 10;
int g_cmp_slt = ((signed _BitInt(70))-1) < 0;

int g_arr[3] = {
	(int)(unsigned _BitInt(70))-1,
	(int)(~((unsigned _BitInt(70))-1)),
	42
};
int g_arr_desig[4] = {
	[1] = (int)(unsigned _BitInt(70))-1,
	[3] = 7
};
int g_arr_ooo[4] = {
	[2] = (int)(((unsigned _BitInt(70))-1) + 5),
	[0] = 9
};
int g_arr_rng[4] = {
	[1 ... 2] = (int)(((unsigned _BitInt(70))-1) + 10)
};
int g_arr_rng_ov1[5] = {
	[0 ... 4] = 111,
	[2] = 999
};
int g_arr_rng_ov2[5] = {
	[0 ... 2] = 222,
	[1 ... 4] = 333
};
int g_arr_rng_ov3[4] = {
	[0 ... 1] = 444,
	[0 ... 1] = 555
};
unsigned _BitInt(70) g_arr70[2] = {
	(unsigned _BitInt(70))-1,
	((unsigned _BitInt(70))-1) + 2
};
int g_after = 0x12345678;

int get_arr(int i) { return g_arr[i]; }
int get_desig(int i) { return g_arr_desig[i]; }
int get_ooo(int i) { return g_arr_ooo[i]; }
int get_rng(int i) { return g_arr_rng[i]; }
int get_after(void) { return g_after; }

/*
 * check-name: compile-i386-init-expr
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl -Wno-override-init $file
 *
 * check-output-ignore
 * check-output-contains: ^g_not:
 * check-output-contains: ^g_not0:
 * check-output-contains: ^g_neg:
 * check-output-contains: ^g_pos:
 * check-output-contains: ^g_add:
 * check-output-contains: ^g_sub:
 * check-output-contains: ^g_mul:
 * check-output-contains: ^g_and:
 * check-output-contains: ^g_or:
 * check-output-contains: ^g_xor:
 * check-output-contains: ^g_shr:
 * check-output-contains: ^g_sshr:
 * check-output-contains: ^g_cmp_lt:
 * check-output-contains: ^g_cmp_slt:
 * check-output-contains: ^g_arr:
 * check-output-contains: ^g_arr_desig:
 * check-output-contains: ^g_arr_ooo:
 * check-output-contains: ^g_arr_rng:
 * check-output-contains: ^g_arr_rng_ov1:
 * check-output-contains: ^g_arr_rng_ov2:
 * check-output-contains: ^g_arr_rng_ov3:
 * check-output-contains: ^g_arr70:
 * check-output-contains: \\.quad[[:space:]]*31$
 * check-output-contains: \\.quad[[:space:]]*255$
 * check-output-contains: \\.quad[[:space:]]*21$
 * check-output-contains: \\.long[[:space:]]*42$
 * check-output-contains: \\.long[[:space:]]*7$
 * check-output-contains: \\.long[[:space:]]*4$
 * check-output-pattern(3): \\.long[[:space:]]*9$
 * check-output-pattern(4): \\.long[[:space:]]*111$
 * check-output-pattern(1): \\.long[[:space:]]*999$
 * check-output-pattern(1): \\.long[[:space:]]*222$
 * check-output-pattern(4): \\.long[[:space:]]*333$
 * check-output-excludes: \\.long[[:space:]]*444$
 * check-output-pattern(2): \\.long[[:space:]]*555$
 * check-output-contains: \\.long[[:space:]]*63$
 * check-output-contains: \\.long[[:space:]]*305419896$
 */
