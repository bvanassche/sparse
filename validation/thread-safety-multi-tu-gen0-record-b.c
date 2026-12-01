/* Companion TU 2: must NOT inherit TU 1's record flags or ts_parent */
struct FwdFlex {
	int n;
	int data;
};

struct WrapFlex {
	struct FwdFlex inner;
	int tail;
};

struct FwdDesig {
	int a;
	int b;
};

struct FwdDesigFwd {
	int a;
	int b;
};

union FwdTrans {
	int a;
	void *p;
};

struct FwdNested {
	int x;
};

static void take_u(union FwdTrans u);

static void tu2_use(void)
{
	struct WrapFlex w = { { 1, 2 }, 3 };
	struct FwdDesig d = { 1, 2 };
	struct FwdDesigFwd df = { 1, 2 };
	struct FwdNested n = { 4 };
	take_u(1);
	(void)w;
	(void)d;
	(void)df;
	(void)n;
}

/*
 * check-name: thread-safety-multi-tu-gen0-record-b
 * check-command: sparse -Wno-decl -Wflexible-array-nested -Wdesignated-init -Wtransparent-union -Wthread-safety -include ./thread-safety-multi-tu-gen0-record.h $file
 *
 * check-error-start
thread-safety-multi-tu-gen0-record-b.c:39:16: warning: incorrect type in argument 1 (invalid types)
thread-safety-multi-tu-gen0-record-b.c:39:16:    expected union FwdTrans u
thread-safety-multi-tu-gen0-record-b.c:39:16:    got int
 * check-error-end
 */
