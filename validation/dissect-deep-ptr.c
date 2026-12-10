/*
 * dissect.c:examine_sym_node() must grow its active-node stack dynamically so
 * valid >64-level pointer typedef chains are never mutated to bad_ctype and
 * their target struct/member definitions are preserved.
 */
struct DeepTarget {
	int field;
};
typedef struct DeepTarget ********dp8;
typedef dp8 ********dp16;
typedef dp16 ********dp24;
typedef dp24 ********dp32;
typedef dp32 ********dp40;
typedef dp40 ********dp48;
typedef dp48 ********dp56;
typedef dp56 ********dp64;
typedef dp64 **dp66;
dp66 g_dp66;

/*
 * check-name: dissect-deep-ptr
 * check-command: test-dissect $file
 *
 * check-output-ignore
 * check-output-contains: def[[:space:]]*s DeepTarget
 * check-output-contains: def[[:space:]]*m DeepTarget\\.field
 * check-output-contains: def[[:space:]]*v g_dp66[[:space:]]*struct DeepTarget
 * check-output-excludes: bad type
 */
