struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-generic
 * check-command: sparse-llvm-dis --keep-target --arch=arm64 --arch=generic -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "e-m:e-p:64:64-i64:64:64-i128:64-f64:64:64-f80:128:128-f128:128"
 * check-output-excludes: target triple =
 * check-output-contains: @g = global %struct\\.S .*, align 8
 */
