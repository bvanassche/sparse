enum E : unsigned short;
typedef typeof((enum E)0) __attribute__((bitwise)) bw_e;

enum E2 : unsigned short;
struct Inner2 {
	typeof((enum E2)0) x;
};
struct Outer2 {
	typeof(*(struct Inner2 *)0) m;
};

enum E3 : unsigned short;
struct Inner3 {
	typeof((enum E3)0) x;
};
struct Outer3 {
	char buf[sizeof(struct Inner3)];
};
