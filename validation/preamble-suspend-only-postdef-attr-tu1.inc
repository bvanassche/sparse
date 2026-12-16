struct __attribute__((packed)) S {
	int a;
	int b;
};

union __attribute__((packed)) U {
	int i;
	long *p;
};
