/*
 * The tentative array definitions of an external global in multiple
 * translation units of a multi-TU compile invocation must result in a single
 * .comm directive with the largest of the sizes of the translation units.
 */
int mta_g[5];
int mta_h[];
int mta_h[];

/*
 * check-name: compile-i386-multi-tu-tentative-array
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl ./backend/compile-i386-multi-tu-tentative-array-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): \\.comm[[:space:]]*mta_g,
 * check-output-pattern(1): \\.comm[[:space:]]*mta_g,20,4
 * check-output-pattern(1): \\.comm[[:space:]]*mta_h,
 * check-output-pattern(1): \\.comm[[:space:]]*mta_h,12,4
 */
