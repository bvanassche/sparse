/*
 * The tentative definitions of an external global in multiple translation
 * units of a multi-TU compile invocation and repeated tentative definitions
 * within the same translation unit must result in a single .comm directive.
 */
int mt_x;
int mt_y;
int mt_y;

/*
 * check-name: compile-i386-multi-tu-tentative
 * check-command: compile --arch=i386 -Wno-decl ./backend/compile-i386-multi-tu-tentative-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): \\.comm[[:space:]]*mt_x,4,4
 * check-output-pattern(1): \\.comm[[:space:]]*mt_y,4,4
 */
