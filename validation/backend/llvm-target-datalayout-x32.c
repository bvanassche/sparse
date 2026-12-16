struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-x32
 * check-command: sparse-llvm-dis --keep-target --os=linux --arch=x86_64 -mx32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "e-m:e-p:32:32-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
 * check-output-contains: target triple = "x86_64-unknown-linux-gnux32"
 * check-output-contains: @g = global %struct\\.S .*, align 8
 */
