extern void lock(void) __attribute__((context(0, 1)));
extern void unlock(void) __attribute__((context(1, 0)));

void f(void);
void f(void)
{
	__context__(1);
	__context__(-1);
}

void g(void);
void g(void)
{
	lock();
	unlock();
}

/*
 * check-name: backend-context
 * check-command: sparse-llvm-dis -m64 $file
 *
 * check-output-ignore
 * check-output-contains: define void @f()
 * check-output-contains: define void @g()
 * check-output-contains: call void @lock()
 * check-output-contains: call void @unlock()
 */
