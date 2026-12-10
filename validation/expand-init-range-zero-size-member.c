/*
 * Designated ranges of zero-sized sub-members do not initialize any bits
 * and hence must not be reported as overlapping with other sub-members.
 * Genuine duplicates of non-empty sub-members must still be reported.
 */
struct empty {};
struct s_empty { struct empty e; int a; int b; };
struct s_empty arr_empty[2] = { [0 ... 1].e = {}, [0 ... 1].b = 1 };

struct s_zla { int z[0]; int a; int b; };
struct s_zla arr_zla[2] = { [0 ... 1].z = {}, [0 ... 1].b = 1 };
struct s_zla arr_zla2[2] = { [0 ... 1].z = {}, [0 ... 1].a = 1, [1].a = 3 };

struct s_sub { int a; struct { int x; } e; int b; };
struct s_sub arr_dup[2] = { [0 ... 1].e = {}, [0 ... 1].e = {} };

struct s_mid { int a; struct empty e; int b; };
struct s_mid arr1[2] = { [0] = { .a = 1, .b = 2 }, [0].e = {} };
struct s_empty arr2[2] = { [0 ... 1].e = {}, [0 ... 1] = { .a = 1 }, [0 ... 1].b = 2 };
struct s_mid arr3[3] = { [0 ... 1] = { .a = 1, .b = 2 }, [0 ... 1].e = {} };
struct s_mid arr_zero_single[2] = { [0].b = 2, [0].a = 1, [0].e = {} };

struct s_zla_mid { int a; int z[0]; int b; };
struct s_zla_mid arr_zla_single[2] = { [0] = { .a = 1, .b = 2 }, [0].z = {} };

/* Genuine overlaps alongside zero-sized sub-members must still warn. */
struct s_mid arr_overlap_single[2] = { [0] = { .a = 1, .b = 2 }, [0].e = {}, [0].a = 3 };
struct s_mid arr_overlap_range[2] = { [0 ... 1].e = {}, [0 ... 1].a = 1, [1].a = 3 };

/*
 * check-name: expand-init-range-zero-size-member
 * check-command: sparse -Wno-decl -Woverride-init $file
 *
 * check-error-start
expand-init-range-zero-size-member.c:12:49: warning: Initializer entry defined twice
expand-init-range-zero-size-member.c:12:66:   also defined here
expand-init-range-zero-size-member.c:15:30: warning: Initializer entry defined twice
expand-init-range-zero-size-member.c:15:48:   also defined here
expand-init-range-zero-size-member.c:27:41: warning: Initializer entry defined twice
expand-init-range-zero-size-member.c:27:79:   also defined here
expand-init-range-zero-size-member.c:28:58: warning: Initializer entry defined twice
expand-init-range-zero-size-member.c:28:75:   also defined here
 * check-error-end
 */
