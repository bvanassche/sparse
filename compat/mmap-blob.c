#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>

#if defined(__SANITIZE_ADDRESS__)
#define SPARSE_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define SPARSE_ASAN 1
#endif
#endif

#ifdef SPARSE_ASAN
#include <sanitizer/lsan_interface.h>
#endif

/*
 * Allow old BSD naming too, it would be a pity to have to make a
 * separate file just for this.
 */
#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif

/*
 * Our blob allocator enforces the strict CHUNK size
 * requirement, as a portability check.
 *
 * Under AddressSanitizer, allocate slabs through the sanitizer-tracked heap
 * allocator instead of raw mmap(). Otherwise, when the kernel maps a slab
 * immediately after an ASan heap chunk, detect_invalid_pointer_pairs=2 can
 * mistake two pointers >2048 bytes apart inside that slab for out-of-bounds
 * pointers past the preceding heap chunk and report invalid-pointer-pair.
 */
void *blob_alloc(unsigned long size)
{
	void *ptr;

	if (!size || (size & (CHUNK - 1)))
		die("internal error: bad allocation size (%lu bytes)", size);
#ifdef SPARSE_ASAN
	if (posix_memalign(&ptr, 4096, size) != 0)
		return NULL;
	memset(ptr, 0, size);
	/* Most sparse allocators intentionally retain slabs until process exit. */
	__lsan_ignore_object(ptr);
#else
	ptr = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (ptr == MAP_FAILED)
		ptr = NULL;
#endif
	return ptr;
}

void blob_free(void *addr, unsigned long size)
{
	if (!size || (size & (CHUNK - 1)) || ((unsigned long) addr & 4095))
		die("internal error: bad blob free (%lu bytes at %p)", size, addr);
#ifdef SPARSE_ASAN
	free(addr);
#elif !defined(DEBUG)
	munmap(addr, size);
#else
	mprotect(addr, size, PROT_NONE);
#endif
}
