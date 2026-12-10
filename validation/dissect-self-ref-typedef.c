/*
 * Self-referential struct and union members whose type refers back to a
 * pointer type that is still being resolved (a C89 pointer typedef, or a
 * typeof() of an object whose type is a pointer to the struct) are not
 * typeof cycles and must not be reported as bad type.
 */
typedef struct S *S_ptr;
struct S { S_ptr next; int x; };
int f(S_ptr s) { return s->next->x; }

union U; typedef union U *U_ptr;
union U { U_ptr unext; int ux; };
int g(U_ptr u) { return u->unext->ux; }

struct T; struct T *p;
struct T { typeof(p) tnext; int tx; };
int h(struct T *t) { return t->tnext->tx; }

struct V; struct V *pv; typeof(pv) qv;
struct V { typeof(qv) vnext; int vx; };
int k(struct V *v) { return v->vnext->vx; }

/*
 * check-name: dissect-self-ref-typedef
 * check-command: test-dissect -std=gnu11 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: def[[:space:]]*m S\\.next[[:space:]]*struct S \\*
 * check-output-contains: [[:space:]]-r-[[:space:]]*m S\\.x[[:space:]]*int
 * check-output-contains: def[[:space:]]*m U\\.unext[[:space:]]*union U \\*
 * check-output-contains: [[:space:]]-r-[[:space:]]*m U\\.ux[[:space:]]*int
 * check-output-contains: def[[:space:]]*m T\\.tnext[[:space:]]*struct T \\*
 * check-output-contains: [[:space:]]-r-[[:space:]]*m T\\.tx[[:space:]]*int
 * check-output-contains: def[[:space:]]*m V\\.vnext[[:space:]]*struct V \\*
 * check-output-contains: def[[:space:]]*v qv[[:space:]]*struct V \\*
 * check-output-contains: [[:space:]]-r-[[:space:]]*m V\\.vx[[:space:]]*int
 * check-output-excludes: bad type
 */
