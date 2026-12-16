struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-ppc64-le
 * check-command: sparse-llvm-dis --keep-target --os=linux --arch=ppc64 -m64 -mlittle-endian -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "e-m:e-i64:64-
 * check-output-contains: target triple = "powerpc64le-unknown-linux-gnu"
 * check-output-contains: @g = global %struct\\.S .*, align 8
 */
