typedef unsigned short __attribute__((bitwise)) be16;
typedef int __attribute__((bitwise)) be32;
typedef unsigned long __attribute__((bitwise)) beul;

enum __attribute__((bitwise)) be_enum {
	BE_ZERO = 0,
};

long long widen_be32(be32 x);
long long widen_be32(be32 x)
{
	return (__attribute__((force)) long long)x;
}

short narrow_be32(be32 x);
short narrow_be32(be32 x)
{
	return (__attribute__((force)) short)x;
}

be32 to_be32(int x);
be32 to_be32(int x)
{
	return (__attribute__((force)) be32)x;
}

long long widen_be_enum(enum be_enum e);
long long widen_be_enum(enum be_enum e)
{
	return (__attribute__((force)) long long)e;
}

int cast_fouled(be16 x);
int cast_fouled(be16 x)
{
	return (__attribute__((force)) int)~x;
}

long long widen_fouled(be16 x);
long long widen_fouled(be16 x)
{
	return (__attribute__((force)) long long)~x;
}

void *beul_to_ptr(beul x);
void *beul_to_ptr(beul x)
{
	return (__attribute__((force)) void *)x;
}

beul ptr_to_beul(void *p);
beul ptr_to_beul(void *p)
{
	return (__attribute__((force)) beul)p;
}

/*
 * check-name: backend-bitwise-cast
 * check-command: sparse-llvm-dis -m64 $file
 *
 * check-output-ignore
 * check-output-contains: define i64 @widen_be32(i32
 * check-output-contains: define i16 @narrow_be32(i32
 * check-output-contains: define i32 @to_be32(i32
 * check-output-contains: define i64 @widen_be_enum(i32
 * check-output-contains: define i32 @cast_fouled(i16
 * check-output-contains: define i64 @widen_fouled(i16
 * check-output-contains: inttoptr i64
 * check-output-contains: ptrtoint
 */
