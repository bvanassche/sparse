static int s5 = (int)(unsigned _BitInt(128))-1;
int g5 = (int)(unsigned _BitInt(128))-1;
static unsigned long long u64 = (unsigned _BitInt(128))-1;
static signed _BitInt(17) b17 = (signed _BitInt(17))(unsigned _BitInt(80))-1;
static unsigned _BitInt(7) u7 = (unsigned _BitInt(128))-1;
static _Bool bl1 = (_Bool)(unsigned _BitInt(128))-1;
static _Bool bl2 = (unsigned _BitInt(128))-1;
static _Bool bl_even = (_Bool)(unsigned _BitInt(128))2;

enum E : unsigned char {
	E0 = 255
};
static enum E e1 = (enum E)(unsigned _BitInt(128))-1;
static int s_add = (int)((unsigned _BitInt(128))-1 + 2);
static unsigned _BitInt(128) x128 = (unsigned _BitInt(128))1 << 64;

struct S {
	int x;
	_BitInt(17) y;
};
static struct S gs = {
	(int)(unsigned _BitInt(128))-1,
	(_BitInt(17))(unsigned _BitInt(80))-1
};

int get_all(void)
{
	return s5 + g5 + (int)u64 + (int)b17 + (int)u7 +
	       bl1 + bl2 + bl_even + (int)e1 + s_add + (int)x128 +
	       gs.x + (int)gs.y;
}

/*
 * check-name: llvm-wide-cast-global-init-m32
 * check-command: sparse-llvm-dis -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @s5 = private global i32 -1
 * check-output-contains: @g5 = global i32 -1
 * check-output-contains: @u64 = private global i64 -1
 * check-output-contains: @b17 = private global i32 -1
 * check-output-contains: @u7 = private global i8 127
 * check-output-contains: @bl1 = private global i1 true
 * check-output-contains: @bl2 = private global i1 true
 * check-output-contains: @bl_even = private global i1 true
 * check-output-contains: @e1 = private global i8 -1
 * check-output-contains: @s_add = private global i32 1
 * check-output-contains: @x128 = private global i128 18446744073709551616
 * check-output-contains: @gs = private global %struct\.S { i32 -1, i32 -1 }
 */
