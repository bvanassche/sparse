/*
 * Preamble inline signatures and static locals whose types depend on incomplete
 * struct tags or TU-modified designated_init/bitwise attributes must be
 * refreshed in later translation units so updated sizes and warnings trigger.
 */
struct fwd11 {
	long long x;
};
struct di11 __attribute__((designated_init));
enum __bitwise E11 : int;

int u11_tu2_sz(void)
{
	return sz11();
}

int u11_tu2_mut(void)
{
	return mut11();
}

/*
 * check-name: inline-preamble-tag-generic-mut
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wdesignated-init -Wno-decl -include ./inline-preamble-tag-generic-mut.inc ./inline-preamble-tag-generic-mut-tu1.inc $file
 *
 * check-error-start
./inline-preamble-tag-generic-mut-tu1.inc: note: in included file (through builtin):
./inline-preamble-tag-generic-mut.inc:10:41: error: using member 'x' in incomplete struct fwd11
./inline-preamble-tag-generic-mut.inc:19:16: error: cannot size expression
inline-preamble-tag-generic-mut.c: note: in included file (through builtin):
./inline-preamble-tag-generic-mut.inc:24:34: warning: in initializer for s: positional init of field in struct di11, declared with attribute designated_init
./inline-preamble-tag-generic-mut.inc:24:37: warning: in initializer for s: positional init of field in struct di11, declared with attribute designated_init
./inline-preamble-tag-generic-mut.inc:25:31: warning: cast to restricted E11
./inline-preamble-tag-generic-mut.inc:27:23: warning: cast from restricted E11
 * check-error-end
 *
 * check-output-ignore
 * check-output-contains: ret\.32 *\$8
 */
