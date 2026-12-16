enum E : unsigned short;

struct S_pre {
	typeof((enum E)0) x;
};

struct S_post {
	typeof((enum E)0) x;
};

union U_pre {
	typeof((enum E)0) x;
	unsigned short *p;
};

union U_post {
	typeof((enum E)0) x;
	unsigned short *p;
};
