/*
 * Each translation unit of a multi-TU compile invocation must emit its own
 * storage for tentative array definitions of external globals, sized from
 * the declarations in that translation unit only, even if an earlier
 * translation unit has a tentative definition with the same name.
 */
int mta_g[5];
int mta_h[];
int mta_h[];

/*
 * check-name: compile-i386-multi-tu-tentative-array
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl ./backend/compile-i386-multi-tu-tentative-array-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): \\.comm[[:space:]]*mta_g,4,4
 * check-output-pattern(1): \\.comm[[:space:]]*mta_g,20,4
 * check-output-pattern(1): \\.comm[[:space:]]*mta_h,12,4
 * check-output-pattern(1): \\.comm[[:space:]]*mta_h,4,4
 */
