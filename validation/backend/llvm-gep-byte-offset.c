/*
 * Verify calc_gep() scales byte offsets by i8 (1 byte) rather than pointer
 * size under LLVM 15+ opaque pointers.
 */

struct s {
	int a;
	int b;
	long long c;
};

int read_b(struct s *p)
{
	return p->b;
}

long long read_c(struct s *p)
{
	return p->c;
}

/*
 * check-name: llvm-gep-byte-offset
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: getelementptr inbounds i8, ptr %ARG1\\., i\\(32\\|64\\) 4
 * check-output-contains: getelementptr inbounds i8, ptr %ARG1\\., i\\(32\\|64\\) 8
 */
