/*
 * symbol_type() must invalidate a stale [0 x T] cache on a SYM_ARRAY even
 * when reached through a SYM_NODE wrapper (such as a typedef'd array).
 */
struct S {
	int x, y;
};

Arr g_arr;

extern void sink(void *);

void use(void)
{
	Arr loc;

	loc[3].x = 42;
	sink(&loc);
}

/*
 * check-name: llvm-preamble-typedef-array-node-aux
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl -include backend/llvm-preamble-typedef-array-node-aux.inc backend/llvm-preamble-typedef-array-node-aux-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: @g_arr = global \\[4 x %struct\\.S\\] zeroinitializer
 * check-output-contains: @loc = private global \\[4 x %struct\\.S\\] zeroinitializer
 */
