extern int get_signed(void);
extern void sink(void);

void dead_after_if(int advmss)
{
	int rcv_wnd = 0;
	int full_space = get_signed();

	if (rcv_wnd == 0)
		rcv_wnd = 10;
	else if (full_space < (unsigned long long)rcv_wnd * advmss)
		sink();
	(void)rcv_wnd;
}

void dead_in_if_zero(void)
{
	unsigned int u = get_signed();

	if (0) {
		if (u < 0)
			sink();
		if (u >= 0)
			sink();
	}
}

void dead_via_memop(void)
{
	int flag = 0;

	if (flag) {
		unsigned int u = get_signed();

		if (u < 0)
			sink();
	}
}

void live_forwarder(int cond)
{
	if (cond) {
		unsigned int u = get_signed();

		if (u < 0)
			sink();
	}
}

void live_merged(int a)
{
	unsigned int u = get_signed();

	if (u >= 0)
		sink();
	(void)a;
}

extern unsigned int *get_uptr(void);

int ptr_cmp_zero(void)
{
	unsigned int *p = get_uptr();

	return p < (unsigned int *)0;
}

/*
 * check-name: used-to-be-signed-dead
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
used-to-be-signed-dead.c:45:25: warning: unsigned value that used to be signed checked against zero?
used-to-be-signed-dead.c:43:44: signed value source
used-to-be-signed-dead.c:54:18: warning: unsigned value that used to be signed checked against zero?
used-to-be-signed-dead.c:52:36: signed value source
 * check-error-end
 */
