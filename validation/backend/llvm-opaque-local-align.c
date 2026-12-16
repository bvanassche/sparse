/*
 * Spilled local private globals whose struct fell back to an opaque byte-array
 * LLVM body must still receive LLVMSetAlignment() matching sym->ctype.alignment.
 */
struct __attribute__((aligned(32))) Align32 {
	_Float128 q;
};

_Float128 f_a32(int c, _Float128 v)
{
	struct Align32 s = { 0 };

	if (c)
		s.q = v;
	return s.q;
}

/*
 * check-name: llvm-opaque-local-align
 * check-command: sparse-llvm-dis --keep-target --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @s = private global %struct.Align32 zeroinitializer, align 32
 */
