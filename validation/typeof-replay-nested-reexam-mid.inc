typedef unsigned int __attribute__((bitwise)) be32;
struct Fwd;
struct Mid {
	struct Fwd a[((be32)0 == 1) + 1];
	int after;
};
struct Outer {
	struct Mid m;
	struct Fwd f;
};
