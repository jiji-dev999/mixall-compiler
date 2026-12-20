#ifndef MIXALL_BACKEND_LLVM_H
#define MIXALL_BACKEND_LLVM_H

#include "backend.h"

#include <stdbool.h>

typedef struct {
    bool initialized;
} BackendLLVMContext;

bool backend_llvm_init(void);

Backend* backend_llvm_new(void);

#endif
