// The two builds of cdgbs_patch.inc: one patch evaluated by the current and by
// the reference version of libcdgbs.  Neither throws; see poly::evaluatePatch.
#pragma once

#include "poly/surface.hh"

namespace poly::detail {

PatchSurface evaluateWithCurrent(const std::vector<std::vector<Ribbon>>& loops, double edgeLength,
                                 const SurfaceOptions& options);
PatchSurface evaluateWithReference(const std::vector<std::vector<Ribbon>>& loops, double edgeLength,
                                   const SurfaceOptions& options);

}  // namespace poly::detail
