struct Dep;
struct Box {
	int x;
};
struct Holder {
	int arr[sizeof((struct Box){ .x = 1 }) + sizeof(struct Dep *)];
	typeof((struct Dep *)0) p;
};
