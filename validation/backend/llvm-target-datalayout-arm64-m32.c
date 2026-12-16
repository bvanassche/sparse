struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-arm64-m32
 * check-command: sparse-llvm-dis --keep-target --arch=arm64 -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "e-m:e-p:32:32-i64:32:64-i128:128-
 * check-output-excludes: p:64:64
 * check-output-contains: @g = global %struct\\.S .*, align 4
 */
