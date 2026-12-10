/*
 * Flushing deferred struct/union members on member lookup and preventing
 * show_typename() from resolving unvisited SYM_TYPEOF members in place
 * preserves member types, mem->kind, and typeof symbol references across:
 *   - typeof(((struct S *)0)->a.z) where S.a has typeof type
 *   - array dimensions using sizeof(((struct S *)0)->x)
 *   - mutually recursive typeof struct/union pointers in either order
 *   - deep typeof member chains, extern typeof hops, anonymous inner structs,
 *     self-referential pointers preceding typeof members, and reverse-order
 *     member typeof references.
 */

/* 6A: member dereference through a typeof member inside typeof() */
struct Inner { int z; };
struct Inner in_var;
struct S { typeof(in_var) a; };
typeof(((struct S *)0)->a.z) y;

/* 6B: sizeof member dereference inside an array dimension */
struct S6B { int x; };
int arr6b[sizeof(((struct S6B *)0)->x)];

/* 6C: mutually recursive typeof structs */
struct A *pa;
struct B *pb;
struct B { typeof(pa) a; };
struct A { typeof(pb) b; };

/* 6C swapped declaration order */
struct BS *pbs;
struct AS *pas;
struct BS { typeof(pas) a; };
struct AS { typeof(pbs) b; };

/* Mutually recursive typeof unions */
union UA *pua;
union UB *pub;
union UB { typeof(pua) a; int ub_val; };
union UA { typeof(pub) b; int ua_val; };

/* Deep typeof member chain */
struct L3 { int leaf; };
struct L3 l3_var;
struct L2 { typeof(l3_var) l3; };
struct L2 l2_var;
struct L1 { typeof(l2_var) l2; };
typeof(((struct L1 *)0)->l2.l3.leaf) deep_y;

/* Mutually recursive typeof structs via extern pointers */
struct MA;
struct MB;
extern struct MA *pma;
typeof(pma) qma;
extern struct MB *pmb;
typeof(pmb) qmb;
struct MB { typeof(qma) a; int mbx; };
struct MA { typeof(qmb) b; int max; };
int use_m(struct MA *m) { return m->b->a->max + m->b->mbx; }

/* Self-referential pointer member preceding a typeof member */
struct SA { int x; };
struct SA *psa;
struct SB {
	struct SB *self;
	typeof(psa) a;
};
struct SB sb;

/* Anonymous inner struct with typeof member inside deferred struct */
struct AInner { int az; };
struct AInner ain;
struct AStruct {
	struct {
		typeof(ain) a;
	};
};
typeof(((struct AStruct *)0)->a.az) ay;

/* Reverse-order member typeof reference within the same struct */
struct RInner { int rz; };
struct RInner rin;
struct Rev {
	typeof(((struct Rev *)0)->b.rz) a;
	typeof(rin) b;
};
struct Rev rev_var;

/*
 * check-name: dissect-typeof-member-and-mutual
 * check-command: test-dissect -std=gnu11 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: def[[:space:]]*m S\\.a[[:space:]]*struct Inner
 * check-output-contains: [[:space:]]---[[:space:]]*m S\\.a[[:space:]]*struct Inner
 * check-output-contains: [[:space:]]---[[:space:]]*m Inner\\.z[[:space:]]*int
 * check-output-contains: def[[:space:]]*v y[[:space:]]*int
 * check-output-contains: def[[:space:]]*m S6B\\.x[[:space:]]*int
 * check-output-contains: [[:space:]]---[[:space:]]*m S6B\\.x[[:space:]]*int
 * check-output-contains: def[[:space:]]*v arr6b[[:space:]]*int \\[4\\]
 * check-output-contains: [[:space:]]---[[:space:]]*v pb[[:space:]]*struct B \\*
 * check-output-contains: [[:space:]]---[[:space:]]*v pa[[:space:]]*struct A \\*
 * check-output-contains: def[[:space:]]*m B\\.a[[:space:]]*struct A \\*
 * check-output-contains: def[[:space:]]*m A\\.b[[:space:]]*struct B \\*
 * check-output-contains: [[:space:]]---[[:space:]]*v pas[[:space:]]*struct AS \\*
 * check-output-contains: [[:space:]]---[[:space:]]*v pbs[[:space:]]*struct BS \\*
 * check-output-contains: [[:space:]]---[[:space:]]*v pua[[:space:]]*union UA \\*
 * check-output-contains: [[:space:]]---[[:space:]]*v pub[[:space:]]*union UB \\*
 * check-output-contains: def[[:space:]]*v deep_y[[:space:]]*int
 * check-output-contains: [[:space:]]---[[:space:]]*v qma[[:space:]]*struct MA \\*
 * check-output-contains: [[:space:]]---[[:space:]]*v qmb[[:space:]]*struct MB \\*
 * check-output-contains: [[:space:]]-r-[[:space:]]*m MA\\.max[[:space:]]*int
 * check-output-contains: [[:space:]]-r-[[:space:]]*m MB\\.mbx[[:space:]]*int
 * check-output-contains: [[:space:]]---[[:space:]]*v psa[[:space:]]*struct SA \\*
 * check-output-contains: def[[:space:]]*v ay[[:space:]]*int
 * check-output-contains: def[[:space:]]*m Rev\\.a[[:space:]]*int
 * check-output-contains: def[[:space:]]*m Rev\\.b[[:space:]]*struct RInner
 * check-output-excludes: unknown type
 * check-output-excludes: bad type
 */
