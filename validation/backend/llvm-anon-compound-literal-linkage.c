/*
 * Verify anonymous compound literal globals receive private linkage in
 * sparse-llvm instead of external linkage (which causes duplicate __unnamed_*
 * symbol definitions when linking multiple translation units).
 */

struct pair {
	int a;
	int b;
};

struct pair *gp = &(struct pair){ .a = 1, .b = 2 };
int *gi = &(int){ 42 };
int *ga = (int[2]){ 3, 4 };

/*
 * check-name: llvm-anon-compound-literal-linkage
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @\\.anon = private global
 * check-output-excludes: @\\.anon = global
 * check-output-excludes: @\\.anon\\.1 = global
 * check-output-excludes: @\\.anon\\.2 = global
 */
