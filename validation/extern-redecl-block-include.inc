static inline void h(void)
{
	extern int x;
	extern int (*fp)();
	extern int (*fp2)();

	(void)x;
	(void)fp;
	(void)fp2;
}

extern int x;
extern int (*fp)(int);
extern int (*fp2)(int);
