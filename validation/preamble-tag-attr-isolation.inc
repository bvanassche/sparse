struct S;
union U;

struct S_post;
union U_post;

struct S_def_pre {
	int x;
};

struct S_def_post {
	int x;
};

union U_def_pre {
	int i;
	long *p;
};

union U_def_post {
	int i;
	long *p;
};
