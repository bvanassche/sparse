/*
 * Verify compile-i386 emits valid 32-bit word comparisons for 64-bit and
 * 128-bit equality, inequality, signed/unsigned relational operators, and
 * _Bool conversions instead of invalid %ecx:%ebx or cmpq instructions.
 */

int eq64(long long a, long long b) { return a == b; }
int ne64(long long a, long long b) { return a != b; }
int slt64(long long a, long long b) { return a < b; }
int sle64(long long a, long long b) { return a <= b; }
int sgt64(long long a, long long b) { return a > b; }
int sge64(long long a, long long b) { return a >= b; }
int ult64(unsigned long long a, unsigned long long b) { return a < b; }
int ule64(unsigned long long a, unsigned long long b) { return a <= b; }
int ugt64(unsigned long long a, unsigned long long b) { return a > b; }
int uge64(unsigned long long a, unsigned long long b) { return a >= b; }
_Bool bool64(unsigned long long a) { return (_Bool)a; }

int eq128(unsigned _BitInt(128) a, unsigned _BitInt(128) b) { return a == b; }
int ne128(unsigned _BitInt(128) a, unsigned _BitInt(128) b) { return a != b; }
int slt128(_BitInt(128) a, _BitInt(128) b) { return a < b; }
int ult128(unsigned _BitInt(128) a, unsigned _BitInt(128) b) { return a < b; }
_Bool bool128(unsigned _BitInt(128) a) { return (_Bool)a; }

/*
 * check-name: compile-i386-wide-cmp
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: cmpq
 * check-output-excludes: %ecx:%ebx
 * check-output-contains: ^eq64:
 * check-output-contains: ^slt64:
 * check-output-contains: ^ult64:
 * check-output-contains: ^eq128:
 * check-output-contains: ^slt128:
 * check-output-contains: ^ult128:
 */
