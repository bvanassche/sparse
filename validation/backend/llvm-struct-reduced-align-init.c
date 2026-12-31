struct Normal128 {
	__int128 x;
};

typedef struct Normal128 __attribute__((aligned(4))) S_a4_alias;

extern S_a4_alias g_alias;

__int128 get_alias(void)
{
	return g_alias.x;
}

S_a4_alias g_alias = { 1 };
S_a4_alias g_noext = { 2 };
struct Normal128 __attribute__((aligned(4))) g_var_a4 = { 3 };

struct Outer6 {
	__int128 pad;
	S_a4_alias inner;
} g_o6 = { 1, { 2 } };

S_a4_alias *get_cl(void)
{
	return &(static S_a4_alias){ 4 };
}

typedef struct __attribute__((packed)) {
	char c;
	long long x;
} PackedLeaf;

typedef struct {
	PackedLeaf p;
} PackedWrap;

PackedWrap g_pwrap;
PackedWrap g_pwrap_zero = {};

/*
 * check-name: llvm-struct-reduced-align-init
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g_alias = global %struct\\.Normal128 { i128 1 }, align 4
 * check-output-contains: @g_noext = global %struct\\.Normal128 { i128 2 }, align 4
 * check-output-contains: @g_var_a4 = global %struct\\.Normal128 { i128 3 }, align 4
 * check-output-contains: @g_o6 = global %struct\\.Outer6 { i128 1, %struct\\.Normal128 { i128 2 } }, align 16
 * check-output-contains: @g_pwrap = global %struct\\.PackedWrap zeroinitializer, align 1
 * check-output-contains: @g_pwrap_zero = global %struct\\.PackedWrap zeroinitializer, align 1
 * check-output-contains: @\\.anon = private global %struct\\.Normal128 { i128 4 }, align 4
 */
