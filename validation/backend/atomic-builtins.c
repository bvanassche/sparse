int load_i(int *p);
int load_i(int *p)
{
	return __atomic_load_n(p, 0);
}

long load_l(long *p);
long load_l(long *p)
{
	return __atomic_load_n(p, 0);
}

void *load_p(void **p);
void *load_p(void **p)
{
	return __atomic_load_n(p, 0);
}

void store_i(int *p, int v);
void store_i(int *p, int v)
{
	__atomic_store_n(p, v, 0);
}

void store_l(long *p, long v);
void store_l(long *p, long v)
{
	__atomic_store_n(p, v, 0);
}

int xchg_i(int *p, int v);
int xchg_i(int *p, int v)
{
	return __atomic_exchange_n(p, v, 0);
}

_Bool cmpxchg_i(int *p, int *exp, int v);
_Bool cmpxchg_i(int *p, int *exp, int v)
{
	return __atomic_compare_exchange_n(p, exp, v, 0, 0, 0);
}

int fetch_add_i(int *p);
int fetch_add_i(int *p)
{
	return __atomic_fetch_add(p, 1, 0);
}

long sync_add_l(long *p);
long sync_add_l(long *p)
{
	return __sync_fetch_and_add(p, 1L);
}

char *fetch_add_ptr(char **p, long d);
char *fetch_add_ptr(char **p, long d)
{
	return __atomic_fetch_add(p, d, 0);
}

char *fetch_add_ptr_int(char **p, int d);
char *fetch_add_ptr_int(char **p, int d)
{
	return __atomic_fetch_add(p, d, 0);
}

char *fetch_sub_ptr(char **p, long d);
char *fetch_sub_ptr(char **p, long d)
{
	return __atomic_fetch_sub(p, d, 0);
}

char *add_fetch_ptr(char **p, long d);
char *add_fetch_ptr(char **p, long d)
{
	return __atomic_add_fetch(p, d, 0);
}

char *sync_add_ptr(char **p, long d);
char *sync_add_ptr(char **p, long d)
{
	return __sync_fetch_and_add(p, d);
}

char *sync_sub_ptr(char **p, long d);
char *sync_sub_ptr(char **p, long d)
{
	return __sync_fetch_and_sub(p, d);
}

/*
 * check-name: backend-atomic-builtins
 * check-command: sparse-llvm-dis -m64 $file
 *
 * check-output-ignore
 * check-output-contains: call i32 @__atomic_load_n(
 * check-output-contains: call i64 .*@__atomic_load_n
 * check-output-contains: call void @__atomic_store_n(
 * check-output-contains: call i32 @__atomic_exchange_n(
 * check-output-contains: call i1 @__atomic_compare_exchange_n(
 * check-output-contains: call i32 @__atomic_fetch_add(
 * check-output-contains: call .*@__atomic_fetch_sub(
 * check-output-contains: call .*@__atomic_add_fetch(
 * check-output-contains: call i64 @__sync_fetch_and_add(
 * check-output-contains: call .*@__sync_fetch_and_sub(
 */
