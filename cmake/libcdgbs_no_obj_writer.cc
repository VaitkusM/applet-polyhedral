// Stands in for src/WriteOBJ.cpp in our builds of libcdgbs (both versions).
//
// SurfGBS::writeOBJ is referenced from SurfGBS.cpp, but only called for its
// debug dumps (SurfGBS::debug_outputs, which we never set).  The upstream
// definition includes OpenMesh's MeshIO.hh, which in a static build links the
// whole IO module with its readers and writers for every mesh format; this
// definition keeps all of that out of the applet.
#include <libcdgbs/SurfGBS.hpp>

bool libcdgbs::SurfGBS::writeOBJ(const Mesh&, const std::string&) { return false; }
