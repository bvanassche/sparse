/*
 * TU1 designated_init and transparent_union attributes on preamble-defined
 * TU-dependent tags must apply to both already-cached clones (pre-tag) and
 * future clones after enum changes (post-tag), while reverting cleanly for TU2.
 */
struct S_pre t2_pre = { 1 };
struct S_post t2_post = { 1 };

void take_u2(union U_post u);
void call_u2(unsigned short *p)
{
	take_u2(p);
}

/*
 * check-name: preamble-tag-attr-clone-sync
 * check-command: sparse -std=gnu23 -Wdesignated-init -Wno-decl -include preamble-tag-attr-clone-sync.inc preamble-tag-attr-clone-sync-tu0.inc $file
 *
 * check-error-start
preamble-tag-attr-clone-sync-tu0.inc:3:57: warning: in initializer for a_pre: positional init of field in struct S_pre, declared with attribute designated_init
preamble-tag-attr-clone-sync-tu0.inc:20:26: warning: in initializer for c_post: positional init of field in struct S_post, declared with attribute designated_init
preamble-tag-attr-clone-sync.c:12:17: warning: incorrect type in argument 1 (invalid types)
preamble-tag-attr-clone-sync.c:12:17:    expected union U_post u
preamble-tag-attr-clone-sync.c:12:17:    got unsigned short *p
 * check-error-end
 */
