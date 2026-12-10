/*
 * Each translation unit of a multi-TU compile invocation must emit its own
 * storage for tentative definitions of external globals, even if an earlier
 * translation unit has a tentative definition with the same name. Repeated
 * tentative definitions within the same translation unit must still only be
 * emitted once.
 */
int mt_x;
int mt_y;
int mt_y;

/*
 * check-name: compile-i386-multi-tu-tentative
 * check-command: compile --arch=i386 -Wno-decl ./backend/compile-i386-multi-tu-tentative-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): \\.comm[[:space:]]*mt_x,4,4
 * check-output-pattern(2): \\.comm[[:space:]]*mt_y,4,4
 */
