/* TU 1: declares overloadable and pass_object_size functions */
extern int mt_fn(int x);
extern double mt_fn(double x) __attribute__((overloadable));
extern int pos_mt(const void * __attribute__((pass_object_size(0))) p);

int mt_def_ov(double x) __attribute__((overloadable))
{
	return (int)x;
}

/*
 * check-name: overloadable-multi-tu-normal
 * check-command: sparse -Wno-decl $file overloadable-multi-tu-normal.h
 */
