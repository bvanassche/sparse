/*
 * On s390x ELF ABI, _Float128 has 8-byte alignment (matching LLVM DataLayout
 * f128:64), so a struct containing char and _Float128 must have matching
 * front-end and LLVM layouts and preserve its constant initializer.
 */
struct S {
	char c;
	_Float128 f;
};

_Static_assert(_Alignof(_Float128) == 8, "s390x _Float128 alignment");
_Static_assert(sizeof(struct S) == 24 && _Alignof(struct S) == 8,
	       "s390x struct S layout");

struct S g = { 1, 2.0 };

/*
 * check-name: llvm-s390x-float128-struct
 * check-command: sparse-llvm-dis --keep-target --arch=s390x -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g = global %struct\\.S { i8 1, fp128 .* }, align 8
 */
