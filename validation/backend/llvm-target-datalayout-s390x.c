struct S {
	char c;
	__int128 x;
};

struct S g = { 1, 2 };

/*
 * check-name: llvm-target-datalayout-s390x
 * check-command: sparse-llvm-dis --keep-target --os=linux --arch=s390x -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "E-.*m:e-i1:8:16-i8:8:16-i64:64-i128:64-f128:64-v128:64-a:8:16-n32:64"
 * check-output-contains: target triple = "s390x-unknown-linux-gnu"
 * check-output-contains: @g = global %struct\\.S .*, align 8
 */
