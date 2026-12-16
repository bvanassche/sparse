enum E : unsigned char;

struct S {
	typeof(char[_Alignof(enum E)]) m;
};

struct S *gp = (void *)0;
char (*ap)[_Alignof(enum E)] = (void *)0;
