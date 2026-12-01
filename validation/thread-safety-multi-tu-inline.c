inline int cross_tu_c99_inline(int x)
{
	return x;
}

/*
 * check-name: thread-safety-multi-tu-inline
 * check-command: sparse -Wno-decl -Wthread-safety $file ./thread-safety-multi-tu-inline-b.c
 *
 * check-error-start
./thread-safety-multi-tu-inline-b.c:14:17: warning: writing variable 'cross_data' requires holding mutex 'cross_mu' exclusively
./thread-safety-multi-tu-inline-b.c:15:29: warning: releasing mutex 'cross_mu' that was not held
 * check-error-end
 */
