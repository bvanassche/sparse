/*
 * Verify compile-i386 deduplicates tentative global and static array
 * definitions, suppresses .comm when an initialized definition exists in the
 * same TU, and emits the completed size (or one element if still incomplete).
 */
static int s_arr[];
static int *p_s_arr = s_arr;
static int s_arr[4];

int g_arr[3];
int g_arr[3];

int g_init1[];
int *p_g_init1 = g_init1;
int g_init1[3] = { 1, 2, 3 };

int g_init2[3] = { 4, 5, 6 };
int g_init2[3];

int g_init3[3] = { 7, 8, 9 };
int g_init3[];

static int s_init1[];
static int s_init1[2] = { 10, 11 };

static int s_init2[2] = { 12, 13 };
static int s_init2[];

int g_inc_first[];
int g_inc_first[5];

int g_inc_last[5];
int g_inc_last[];

extern int ext_sized[3];
int ext_sized[];

int g_tent_unsized[];
static int s_tent_unsized[];

int g_zero[0];
int g_zero[0];

int g_al[];
_Alignas(16) int g_al[4];

/*
 * check-name: compile-i386-tentative-array
 * check-command: compile --arch=i386 -std=gnu17 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): \\.local[[:space:]]*s_arr$
 * check-output-pattern(1): \\.comm[[:space:]]*s_arr,16,4$
 * check-output-excludes: \\.comm[[:space:]]*s_arr,0,
 * check-output-pattern(1): \\.comm[[:space:]]*g_arr,12,4$
 * check-output-contains: ^g_init1:$
 * check-output-excludes: \\.comm[[:space:]]*g_init1,
 * check-output-contains: ^g_init2:$
 * check-output-excludes: \\.comm[[:space:]]*g_init2,
 * check-output-contains: ^g_init3:$
 * check-output-excludes: \\.comm[[:space:]]*g_init3,
 * check-output-contains: ^s_init1:$
 * check-output-excludes: \\.comm[[:space:]]*s_init1,
 * check-output-contains: ^s_init2:$
 * check-output-excludes: \\.comm[[:space:]]*s_init2,
 * check-output-pattern(1): \\.comm[[:space:]]*g_inc_first,20,4$
 * check-output-excludes: \\.comm[[:space:]]*g_inc_first,0,
 * check-output-pattern(1): \\.comm[[:space:]]*g_inc_last,20,4$
 * check-output-excludes: \\.comm[[:space:]]*g_inc_last,0,
 * check-output-pattern(1): \\.comm[[:space:]]*ext_sized,12,4$
 * check-output-pattern(1): \\.comm[[:space:]]*g_tent_unsized,4,4$
 * check-output-pattern(1): \\.local[[:space:]]*s_tent_unsized$
 * check-output-pattern(1): \\.comm[[:space:]]*s_tent_unsized,4,4$
 * check-output-pattern(1): \\.comm[[:space:]]*g_zero,0,4$
 * check-output-pattern(1): \\.comm[[:space:]]*g_al,16,16$
 */
