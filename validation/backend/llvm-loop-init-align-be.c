struct NormalF128 {
	_Float128 x;
};

typedef struct NormalF128 __attribute__((aligned(4))) F128_a4;

struct __attribute__((packed)) P_v {
	char c;
	_Float128 f;
};

struct NonPackedA4 {
	char c;
	F128_a4 f;
};

struct NonPackedOuter16 {
	_Float128 a;
	char c;
	F128_a4 f;
};

_Float128 test_pv(int i)
{
	struct P_v arr[100] = { [0 ... 99] = { 1, 2.0 } };
	return arr[i].f;
}

_Float128 test_npa4(int i)
{
	struct NonPackedA4 arr[100] = { [0 ... 99] = { 1, { 2.0 } } };
	return arr[i].f.x;
}

_Float128 test_np16(int i)
{
	struct NonPackedOuter16 arr[100] = { [0 ... 99] = { 1.0, 2, { 3.0 } } };
	return arr[i].f.x;
}

_Float128 test_2d_pv(int i, int j)
{
	struct P_v arr[10][10] = { [0 ... 9] = { [0 ... 9] = { 1, 4.0 } } };
	return arr[i][j].f;
}

_Float128 test_normal_ctrl(int i)
{
	struct NormalF128 arr[100] = { [0 ... 99] = { 5.0 } };
	return arr[i].x;
}

/*
 * check-name: llvm-loop-init-align-be
 * check-command: sparse-llvm-dis --arch=ppc64 -mbig-endian -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): store fp128 \\(2\\.000000e[+]00\\|0xL00000000000000004000000000000000\\), ptr %[0-9]*, align 1$
 * check-output-pattern(1): store fp128 \\(2\\.000000e[+]00\\|0xL00000000000000004000000000000000\\), ptr %[0-9]*, align 4$
 * check-output-pattern(1): store fp128 \\(1\\.000000e[+]00\\|0xL00000000000000003FFF000000000000\\), ptr %[0-9]*, align 16$
 * check-output-pattern(1): store fp128 \\(3\\.000000e[+]00\\|0xL00000000000000004000800000000000\\), ptr %[0-9]*, align 4$
 * check-output-pattern(1): store fp128 \\(4\\.000000e[+]00\\|0xL00000000000000004001000000000000\\), ptr %[0-9]*, align 1$
 * check-output-pattern(1): store fp128 \\(5\\.000000e[+]00\\|0xL00000000000000004001400000000000\\), ptr %[0-9]*, align 16$
 */
