struct __attribute__((capability("mutex"))) mutex { int x; };
static struct mutex mu;
int trylock(struct mutex *m) __attribute__((try_acquire_capability(1, m)));
void unlock(struct mutex *m) __attribute__((release_capability(m)));

/* Every level refers to the previous one eight times. */
union vb_u0 { int x; };
union vb_u1 { union vb_u0 f0; union vb_u0 f1; union vb_u0 f2; union vb_u0 f3; union vb_u0 f4; union vb_u0 f5; union vb_u0 f6; union vb_u0 f7; };
union vb_u2 { union vb_u1 f0; union vb_u1 f1; union vb_u1 f2; union vb_u1 f3; union vb_u1 f4; union vb_u1 f5; union vb_u1 f6; union vb_u1 f7; };
union vb_u3 { union vb_u2 f0; union vb_u2 f1; union vb_u2 f2; union vb_u2 f3; union vb_u2 f4; union vb_u2 f5; union vb_u2 f6; union vb_u2 f7; };
union vb_u4 { union vb_u3 f0; union vb_u3 f1; union vb_u3 f2; union vb_u3 f3; union vb_u3 f4; union vb_u3 f5; union vb_u3 f6; union vb_u3 f7; };
union vb_u5 { union vb_u4 f0; union vb_u4 f1; union vb_u4 f2; union vb_u4 f3; union vb_u4 f4; union vb_u4 f5; union vb_u4 f6; union vb_u4 f7; };
union vb_u6 { union vb_u5 f0; union vb_u5 f1; union vb_u5 f2; union vb_u5 f3; union vb_u5 f4; union vb_u5 f5; union vb_u5 f6; union vb_u5 f7; };
union vb_u7 { union vb_u6 f0; union vb_u6 f1; union vb_u6 f2; union vb_u6 f3; union vb_u6 f4; union vb_u6 f5; union vb_u6 f6; union vb_u6 f7; };
union vb_u8 { union vb_u7 f0; union vb_u7 f1; union vb_u7 f2; union vb_u7 f3; union vb_u7 f4; union vb_u7 f5; union vb_u7 f6; union vb_u7 f7; };
union vb_u9 { union vb_u8 f0; union vb_u8 f1; union vb_u8 f2; union vb_u8 f3; union vb_u8 f4; union vb_u8 f5; union vb_u8 f6; union vb_u8 f7; };
union vb_u10 { union vb_u9 f0; union vb_u9 f1; union vb_u9 f2; union vb_u9 f3; union vb_u9 f4; union vb_u9 f5; union vb_u9 f6; union vb_u9 f7; };
union vb_u11 { union vb_u10 f0; union vb_u10 f1; union vb_u10 f2; union vb_u10 f3; union vb_u10 f4; union vb_u10 f5; union vb_u10 f6; union vb_u10 f7; };
union vb_u12 { union vb_u11 f0; union vb_u11 f1; union vb_u11 f2; union vb_u11 f3; union vb_u11 f4; union vb_u11 f5; union vb_u11 f6; union vb_u11 f7; };
void vb_sink(const int *p, union vb_u12 q);

static void vb_shared_record(void)
{
	int x = 0;
	union vb_u12 q = { 0 };

	if (trylock(&mu)) {
		vb_sink(&x, q);
		unlock(&mu);
	}
}

/*
 * check-name: thread-safety: shared types are not walked exponentially
 * check-command: sparse -Wno-decl -Wthread-safety $file
 * check-timeout: 10
 */
