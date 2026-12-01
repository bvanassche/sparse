/*
 * Multi-TU isolation for -include forward-declared records defined in TU 1
 * with flexible array members, designated_init, transparent_union, and
 * nested ts_parent.
 */
struct FwdFlex {
	int n;
	int data[];
};

struct __attribute__((designated_init)) FwdDesig {
	int a;
	int b;
};

struct __attribute__((designated_init)) FwdDesigFwd;

union __attribute__((transparent_union)) FwdTrans {
	int a;
	void *p;
};

struct Outer1 {
	struct FwdNested {
		int x;
	} f;
};

static void tu1_take_u(union FwdTrans u);

static void tu1_use(void)
{
	struct FwdDesig d = { .a = 1, .b = 2 };
	struct Outer1 o = { .f = { 3 } };
	tu1_take_u(1);
	(void)d;
	(void)o;
}

/*
 * check-name: thread-safety-multi-tu-gen0-record
 * check-command: sparse -Wno-decl -Wflexible-array-nested -Wdesignated-init -Wtransparent-union -Wthread-safety -include ./thread-safety-multi-tu-gen0-record.h $file ./thread-safety-multi-tu-gen0-record-b.c
 *
 * check-error-start
thread-safety-multi-tu-gen0-record.c:18:39: warning: attribute __transparent_union__
./thread-safety-multi-tu-gen0-record-b.c:39:16: warning: incorrect type in argument 1 (invalid types)
./thread-safety-multi-tu-gen0-record-b.c:39:16:    expected union FwdTrans u
./thread-safety-multi-tu-gen0-record-b.c:39:16:    got int
 * check-error-end
 */
