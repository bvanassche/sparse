struct S {
	char c;
	void *p;
	long long ll;
	__int128 x;
};

struct S g = { 1, (void *)0, 2, 3 };

/*
 * check-name: llvm-target-datalayout-s390x-le
 * check-command: sparse-llvm-dis --keep-target --arch=s390x -mlittle-endian -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "e-m:e-p:64:64-i64:64:64-i128:64-f64:64:64-f128:64"
 * check-output-excludes: target triple = "s390x
 * check-output-contains: @g = global %struct\\.S .*, align 8
 */
