/*
 * In multi-TU compile invocations, static objects and functions of the first
 * translation unit must also get a .1 suffix so they do not collide with
 * external definitions or hijack extern declarations of the same name in
 * later translation units.
 */
int se_def = 2;
extern int se_ext;
int se_fn(void)
{
	return se_def + se_ext;
}
int se_get2(void)
{
	return se_fn();
}

/*
 * check-name: compile-i386-multi-tu-static-extern
 * check-command: compile --arch=i386 -Wno-decl ./backend/compile-i386-multi-tu-static-extern-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^se_def\\.1:$
 * check-output-pattern(1): ^se_def:$
 * check-output-pattern(1): ^se_ext\\.1:$
 * check-output-excludes: ^se_ext:
 * check-output-pattern(1): ^se_fn\\.1:$
 * check-output-pattern(1): ^se_fn:$
 * check-output-pattern(1): movl[[:space:]]*se_ext\\.1,
 * check-output-pattern(1): movl[[:space:]]*se_ext,
 * check-output-pattern(1): call[[:space:]]*se_fn\\.1$
 * check-output-pattern(1): call[[:space:]]*se_fn$
 */
