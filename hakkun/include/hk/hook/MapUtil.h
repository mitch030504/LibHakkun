#pragma once

#include "hk/types.h"

namespace hk::hook {

    ptr findAslr(size searchSize);
    // An ASLR-region address congruent to congruentTo modulo 64 KB (an alias a file-mapping host can make: MapUtil.cpp).
    ptr findAslrCongruent(size searchSize, ptr congruentTo);
    ptr findStack(size searchSize);
    Result mapRoToRw(ptr addr, size mapSize, ptr* outRw);

} // namespace hk::hook
