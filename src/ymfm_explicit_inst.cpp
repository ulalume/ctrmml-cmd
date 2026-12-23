// YmfmYm2612Device calls fm_engine_base::output(), a template that optimized
// GCC and MSVC builds of ymfm_opn.cpp inline without emitting a symbol to link.

#include <ymfm_opn.h>
#include <ymfm_fm.ipp>

namespace ymfm {

template void fm_engine_base<opn_registers_base<true>>::output(
	ymfm_output<2> &output, uint32_t rshift, int32_t clipmax, uint32_t chanmask) const;

} // namespace ymfm
