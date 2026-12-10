/*
 * Overriding a flexible array member with a later initializer list or string
 * literal must clear earlier flexible array spans and shrink the emitted
 * object size to match gcc, while element-level overrides preserve other
 * elements and clear only the overridden sub-object.
 */

struct pair {
	int a, b;
};

struct fam_i {
	int n;
	int d[];
};

struct fam_c {
	int n;
	char c;
	char d[];
};

struct fam_0 {
	int d[];
};

struct fam_s {
	int n;
	struct pair d[];
};

struct fam_i fi_ovr = { 1, { 10, 20, 30 }, .d = { 99 } };
struct fam_i fi_desig = { 1, .d = { 10, 20, 30 }, .d = { 99 } };
struct fam_i fi_elem = { 1, { 10, 20, 30 }, .d[0] = 99 };
struct fam_i fi_empty = { 1, { 10, 20, 30 }, .d = {} };
struct fam_c fc_ovr = { 1, 2, "abcdef", .d = "xy" };
struct fam_c fc_empty = { 1, 2, "abcdef", .d = "" };
struct fam_c fc_l2s = { 1, 2, .d = { 'a', 'b', 'c', 'd', 'e', 'f', 0 }, .d = "xy" };
struct fam_c fc_s2l = { 1, 2, .d = "abcdef", .d = { 'x', 'y', 0 } };
struct fam_0 f0_ovr = { { 1, 2, 3 }, .d = { 9 } };
struct fam_s fs_ovr = { 1, .d = { { 1, 2 }, { 3, 4 } }, .d = { { 9 } } };
struct fam_s fs_elem = { 1, .d = { { 1, 2 }, { 3, 4 } }, .d[0] = { 9 } };

/*
 * check-name: compile-i386-flex-array-override
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl -Wno-override-init $file
 *
 * check-output-ignore
 * check-output-contains: \\.size[[:space:]]*fi_ovr, 8$
 * check-output-contains: \\.size[[:space:]]*fi_desig, 8$
 * check-output-contains: \\.size[[:space:]]*fi_elem, 16$
 * check-output-contains: \\.size[[:space:]]*fi_empty, 16$
 * check-output-contains: \\.size[[:space:]]*fc_ovr, 11$
 * check-output-contains: \\.size[[:space:]]*fc_empty, 9$
 * check-output-contains: \\.size[[:space:]]*fc_l2s, 11$
 * check-output-contains: \\.size[[:space:]]*fc_s2l, 11$
 * check-output-contains: \\.size[[:space:]]*f0_ovr, 4$
 * check-output-contains: \\.size[[:space:]]*fs_ovr, 12$
 * check-output-contains: \\.size[[:space:]]*fs_elem, 20$
 */
