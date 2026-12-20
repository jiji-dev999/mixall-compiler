#ifndef MIXALL_MONOMORPH_H
#define MIXALL_MONOMORPH_H

#include <stdbool.h>
#include "ast.h"

/*
 * Expands generic structs and generic functions across all AST units
 * via compile-time monomorphization before semantic analysis.
 */
bool monomorphize_units(AstUnit** units, size_t unit_count);

#endif
