/*
 * A tentative definition of a sized static array in an -include preamble
 * must determine the size of the array in every translation unit, also if
 * a later translation unit only refers to it through a declaration of an
 * array with unknown size. Emitting a zero-sized array would make the
 * accesses through that declaration corrupt neighboring objects.
 */
extern int b[];

int f2(void)
{
	extern int a[], c[], d[], e[];
	extern const int k[];

	a[3] = 2;
	b[3] = 3;
	c[3] = 4;
	d[3] = 5;
	return k[1] + e[1];
}

static int e[4] = { 1, 2, 3, 4 };

/*
 * check-name: llvm-multi-tu-preamble-tentative-array
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-tentative-array.inc backend/llvm-multi-tu-preamble-tentative-array-tu1.inc $file
 *
 * check-output-ignore
 * check-output-excludes: \\[0 x i32\\]
 * check-output-pattern(2): @a[.0-9]* = private global \\[4 x i32\\] zeroinitializer, align 4
 * check-output-contains: @a\\.[0-9][0-9]* = private global \\[4 x i32\\] zeroinitializer, align 4
 * check-output-pattern(2): @b[.0-9]* = private global \\[4 x i32\\] zeroinitializer, align 4
 * check-output-pattern(2): @c[.0-9]* = private global \\[4 x i32\\] zeroinitializer, align 4
 * check-output-pattern(2): @d[.0-9]* = private global \\[4 x i32\\] zeroinitializer, align 16
 * check-output-pattern(2): @k[.0-9]* = private constant \\[4 x i32\\] zeroinitializer, align 4
 * check-output-contains: @e\\.[0-9][0-9]* = private global \\[4 x i32\\] \\[i32 1, i32 2, i32 3, i32 4\\], align 4
 * check-output-contains: store i32 2, \\(i32\\* bitcast (i8\\* \\|ptr \\)getelementptr inbounds (i8, \\(i8\\* bitcast (\\[4 x i32\\]\\* @a\\.[0-9][0-9]* to i8\\*)\\|ptr @a\\.[0-9][0-9]*\\), i[0-9]* 12)
 */
