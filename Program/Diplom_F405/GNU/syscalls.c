#include <errno.h>
#include <stddef.h>
#include <stdint.h>

extern char __heap_start[];
extern char __heap_end[];

/* newlib's allocator, if linked, must stay inside the reserved region. */
void *_sbrk(ptrdiff_t increment)
{
    static ptrdiff_t used;
    const ptrdiff_t capacity = (ptrdiff_t)((uintptr_t)__heap_end - (uintptr_t)__heap_start);
    char *previous = __heap_start + used;
    if (increment < -used || increment > capacity - used) {
        errno = ENOMEM;
        return (void *)-1;
    }
    used += increment;
    return previous;
}
