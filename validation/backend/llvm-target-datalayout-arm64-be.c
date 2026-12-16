struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-arm64-be
 * check-command: sparse-llvm-dis --keep-target --os=linux --arch=arm64 -m64 -mbig-endian -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "E-m:e-.*i8:8:32-i16:16:32-i64:64-i128:128-n32:64-S128
 * check-output-contains: target triple = "aarch64_be-unknown-linux-gnu"
 * check-output-contains: @g = global %struct\\.S .*, align 8
 */
