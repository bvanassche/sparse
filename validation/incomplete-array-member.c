/*
 * Arrays of incomplete types and 2D arrays with an unsized inner dimension in
 * structs or unions must still be diagnosed (and must not repeat errors),
 * while re-examining a struct after its incomplete element type is completed
 * must clear any stale has_flex_array bit.
 */
struct sf;
struct bad_s {
	struct sf a[4];
	int x;
};
union bad_u {
	struct sf a[4];
};

enum ef : unsigned char;
struct bad_2d_s {
	enum ef a[4][];
	int x;
};
union bad_2d_u {
	enum ef a[4][];
};

struct bad_last {
	struct sf a[4];
};
static struct bad_last bad_last_arr[2];

struct sf_late {
	int v;
};
static struct late_arr late_arr_ok[2];

int f_errors(void)
{
	return (int)(sizeof(struct bad_s) + sizeof(struct bad_s) +
		     sizeof(union bad_u) + sizeof(union bad_u) +
		     sizeof(struct bad_2d_s) + sizeof(union bad_2d_u));
}

int f_sizeof(void)
{
	return (int)(sizeof(struct bad_last) + sizeof(bad_last_arr) +
		     sizeof(struct late_arr) + sizeof(late_arr_ok));
}

/*
 * check-name: incomplete-array-member
 * check-command: sparse -std=gnu23 -Wno-decl -Wflexible-array-sizeof -Wflexible-array-array -include ./incomplete-array-member.inc $file
 *
 * check-error-start
incomplete-array-member.c:28:36: warning: array of flexible structures
incomplete-array-member.c:9:19: error: flexible array member 'a' is not last
incomplete-array-member.c:13:19: error: flexible array member 'a' in a union
incomplete-array-member.c:18:17: error: flexible array member 'a' is not last
incomplete-array-member.c:22:17: error: flexible array member 'a' in a union
incomplete-array-member.c:44:22: warning: using sizeof on a flexible structure
 * check-error-end
 */
