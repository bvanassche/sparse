struct Dep;
struct S {
	typeof((struct Dep *)0) p;
	int x;
};
union U {
	typeof((struct Dep *)0) p;
	long l;
};
