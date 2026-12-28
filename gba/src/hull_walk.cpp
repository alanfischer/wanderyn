// hop-godot's walk of a map's hull (hop_bsp_hull.h's recursive_hull_check_in), for a point in a tree
// of clipnodes, which is every trace of a player or a creature against a map: ARM code in IWRAM. In
// the cartridge it was a tenth of a frame where a few creatures are about. The Makefile builds this
// for size, gba.ld puts it in IWRAM, and it is linked first, so that every other object's copy gives way to
// it; fixed16_gba.h keeps them from inlining their own.
namespace hopbsp { // inlined here, where -Os would call it at every node
template <typename S> struct hull_math;
template <typename S>
__attribute__((always_inline)) inline S plane_dist(const typename hull_math<S>::plane &, const S[3]);
} // namespace hopbsp

#include <hop/fixed16.h>
#include <hop_bsp_hull.h>

using F = hop::fixed16;
template bool hopbsp::recursive_hull_check_in<true, false, F>(const hopbsp::hull<F> &, int, F, F, const F[3], const F[3],
                                                              int, hopbsp::hull_trace<F> &, const hopbsp::sweep_skin<F> &);
