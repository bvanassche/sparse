typedef unsigned int __attribute__((bitwise)) be32;
struct Fwd;
struct Outer {
	struct Fwd a[((be32)0 == 1) + 1];
	int after;
};
