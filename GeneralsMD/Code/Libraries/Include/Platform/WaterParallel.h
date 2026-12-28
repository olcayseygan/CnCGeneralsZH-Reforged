/* How a water mesh step runs its independent items: in line here, on the job pool in the renderer. */
#pragma once
#include <cstddef>

namespace WaterParallel {
struct Serial {
    template<class Body> void operator()(size_t count, size_t, const Body &body) const {
        for (size_t i=0;i<count;++i) body(i);
    }
};
}
