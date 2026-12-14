// Patches by the libcdgbs the original program was written against
// (extern/libcdgbs-reference).  The build renames the library's namespaces for
// this file and for the library itself, so that both versions fit into one
// program: see ph_libcdgbs_reference in cmake/ThirdParty.cmake.
#define POLY_CDGBS_EVALUATE evaluateWithReference
#define POLY_CDGBS_REFERENCE
#include "cdgbs_patch.inc"
