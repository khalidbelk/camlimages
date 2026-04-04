#include <stdint.h>

/* OCaml 4 compatibility for out-of-heap pointer values. */
#ifndef Val_ptr
#define Val_ptr(p)       ((value)(uintptr_t)(p))
#endif

#ifndef Ptr_val
#define Ptr_val(v)       ((void *)(uintptr_t)(v))
#endif
