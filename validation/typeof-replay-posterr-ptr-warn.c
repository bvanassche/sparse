/*
 * Pointer-typed typeof expressions over compound literals (both address-of
 * and decayed array compound literals) must preserve suppressed inner type
 * warnings across create_pointer() so they replay once when later unblocked.
 */
typedef unsigned int __attribute__((bitwise)) be32;

struct Flex {
	int n;
	int a[];
};

struct Nested {
	struct Flex f;
};

struct S_ptr_only {
	typeof(((void)(int){ 1 + (void)0 }, &(struct Flex[2]){ 0 })) p_flex;
	typeof(((void)(int){ 1 + (void)0 }, &(struct Nested){ 0 })) p_nest;
	typeof(((void)(int){ 1 + (void)0 }, (struct Flex[2]){ 0 })) d_flex;
	typeof(((void)(int){ 1 + (void)0 }, (int[((be32)0 == 1) + 1]){ 0 })) d_bw;
};

int f0(void)
{
	(void)undef_iso;
	return (int)sizeof(struct S_ptr_only);
}

int f1(void)
{
	return (int)sizeof(struct S_ptr_only);
}

int f2(void)
{
	return (int)sizeof(struct S_ptr_only);
}

/*
 * check-name: typeof-replay-posterr-ptr-warn
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wflexible-array-array -Wflexible-array-nested -Wno-decl $file
 *
 * check-error-start
typeof-replay-posterr-ptr-warn.c:26:15: error: undefined identifier 'undef_iso'
typeof-replay-posterr-ptr-warn.c:18:32: error: incompatible types for operation (+):
typeof-replay-posterr-ptr-warn.c:18:32:    int
typeof-replay-posterr-ptr-warn.c:18:32:    void
typeof-replay-posterr-ptr-warn.c:18:32: error: non-constant initializer for static object
typeof-replay-posterr-ptr-warn.c:19:32: error: incompatible types for operation (+):
typeof-replay-posterr-ptr-warn.c:19:32:    int
typeof-replay-posterr-ptr-warn.c:19:32:    void
typeof-replay-posterr-ptr-warn.c:19:32: error: non-constant initializer for static object
typeof-replay-posterr-ptr-warn.c:20:32: error: incompatible types for operation (+):
typeof-replay-posterr-ptr-warn.c:20:32:    int
typeof-replay-posterr-ptr-warn.c:20:32:    void
typeof-replay-posterr-ptr-warn.c:20:32: error: non-constant initializer for static object
typeof-replay-posterr-ptr-warn.c:21:32: error: incompatible types for operation (+):
typeof-replay-posterr-ptr-warn.c:21:32:    int
typeof-replay-posterr-ptr-warn.c:21:32:    void
typeof-replay-posterr-ptr-warn.c:21:32: error: non-constant initializer for static object
typeof-replay-posterr-ptr-warn.c:18:58: warning: array of flexible structures
typeof-replay-posterr-ptr-warn.c:14:21: warning: nested flexible array
typeof-replay-posterr-ptr-warn.c:20:57: warning: array of flexible structures
typeof-replay-posterr-ptr-warn.c:21:52: warning: restricted be32 degrades to integer
 * check-error-end
 */
