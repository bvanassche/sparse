/*
 * The output of all translation units of a multi-TU compile invocation is
 * assembled as a single file. Hence, like a linker for common symbols,
 * the tentative definitions of an external object in multiple translation
 * units must be merged into a single .comm directive with the largest size,
 * and no .comm directive may be emitted for an object that is defined in
 * any translation unit.
 */
int mc_arr[5];
int mc_def;
int mc_late = 2;
int mc_cnt;
int mc_stat;

/*
 * check-name: compile-i386-multi-tu-common
 * check-command: compile --arch=i386 -Wno-decl ./backend/compile-i386-multi-tu-common-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): \\.comm[[:space:]]*mc_arr,
 * check-output-contains: \\.comm[[:space:]]*mc_arr,20,4$
 * check-output-pattern(1): \\.comm[[:space:]]*mc_cnt,
 * check-output-excludes: \\.comm[[:space:]]*mc_def,
 * check-output-excludes: \\.comm[[:space:]]*mc_late,
 * check-output-pattern(1): ^mc_def:$
 * check-output-pattern(1): ^mc_late:$
 * check-output-pattern(1): ^mc_stat\\.1:$
 * check-output-pattern(1): \\.comm[[:space:]]*mc_stat,4,4
 */
