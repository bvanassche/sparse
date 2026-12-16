struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-arm-m64
 * check-command: sparse-llvm-dis --keep-target --arch=arm -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "e-m:e-p:64:64-i64:64:64-i128:64-
 * check-output-excludes: p:32:32
 * check-output-contains: @g = global %struct\\.S .*, align 8
 */
