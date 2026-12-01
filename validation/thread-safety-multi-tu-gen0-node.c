struct G0 {
	int x;
};

int g0_size_a(void)
{
	return (int)sizeof(g0_var);
}

/*
 * check-name: thread-safety-multi-tu-gen0-node
 * check-command: sparse -std=c11 -Wno-decl -Wthread-safety -include ./thread-safety-multi-tu-gen0-node.h $file ./thread-safety-multi-tu-gen0-node-b.c
 */
