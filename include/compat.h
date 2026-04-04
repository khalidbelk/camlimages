#include <stdint.h>
#include <caml/version.h>

/* OCaml 4 compatibility for out-of-heap pointer values. */
#if OCAML_VERSION_MAJOR < 5
#  ifndef Val_ptr
#    define Val_ptr(p)    ((value)(uintptr_t)(p))
#  endif

#  ifndef Ptr_val
#    define Ptr_val(v)    ((void *)(uintptr_t)(v))
#  endif
#endif
