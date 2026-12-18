#include "hk/hook/MapUtil.h"
#include "hk/diag/diag.h"
#include "hk/svc/api.h"
#include "hk/svc/types.h"
#include "hk/types.h"
#include "hk/util/Random.h"

namespace hk::hook {

    static bool regionsOverlap(ptr a, size aSize, ptr b, size bSize) {
        return a < b + bSize && b < a + aSize;
    }

    // congruentTo: when set, the address found is congruent to it modulo 64 KB (cAliasGranule). A host that emulates
    // MapProcessMemory with file-mapping views (Windows: views start on 64 KB boundaries, at 64 KB section offsets) can
    // alias a page only at such an address; on the console any page works, so this costs nothing there.
    static constexpr size cAliasGranule = 0x10000;

    static hk_alwaysinline ptr findMap(size searchSize, svc::InfoType searchRegionAddr, svc::InfoType searchRegionSize,
                                       ptr congruentTo = 0, bool congruent = false) {
        searchSize = alignUpPage(searchSize);

        const u64 regionStart = HK_UNWRAP(svc::GetInfo(searchRegionAddr, svc::PseudoHandle::CurrentProcess, 0));
        const u64 regionSize = HK_UNWRAP(svc::GetInfo(searchRegionSize, svc::PseudoHandle::CurrentProcess, 0));

        const u64 aliasStart = HK_UNWRAP(svc::GetInfo(svc::InfoType_AliasRegionAddress, svc::PseudoHandle::CurrentProcess, 0));
        const u64 aliasSize = HK_UNWRAP(svc::GetInfo(svc::InfoType_AliasRegionSize, svc::PseudoHandle::CurrentProcess, 0));

        const u64 heapStart = HK_UNWRAP(svc::GetInfo(svc::InfoType_HeapRegionAddress, svc::PseudoHandle::CurrentProcess, 0));
        const u64 heapSize = HK_UNWRAP(svc::GetInfo(svc::InfoType_HeapRegionSize, svc::PseudoHandle::CurrentProcess, 0));

        const size step = congruent ? cAliasGranule : cPageSize;
        const ptr first = congruent ? ((regionStart + cAliasGranule - 1) & ~(cAliasGranule - 1)) + (congruentTo & (cAliasGranule - 1))
                                    : regionStart;
        size maxPage = (regionStart + regionSize - searchSize - first) / step;

        while (true) {
            size randomPage = util::getRandomU64() % maxPage;

            ptr attempt = first + randomPage * step;
            svc::MemoryInfo memInfo;
            u32 pageInfo;

            HK_ABORT_UNLESS_R(svc::QueryMemory(&memInfo, &pageInfo, attempt));

            // (congruent: the whole 64 KB-rounded span is free too - the host's view covers it)
            const ptr spanStart = congruent ? attempt & ~(cAliasGranule - 1) : attempt;
            const ptr spanEnd = congruent ? (attempt + searchSize + cAliasGranule - 1) & ~(cAliasGranule - 1) : attempt + searchSize;
            if (memInfo.state == svc::MemoryState_Free && spanStart >= memInfo.base_address
                && spanEnd <= memInfo.base_address + memInfo.size
                && !regionsOverlap(attempt, searchSize, aliasStart, aliasSize)
                && !regionsOverlap(attempt, searchSize, heapStart, heapSize))
                return attempt;
        }
    }

    ptr findAslr(size searchSize) {
        return findMap(searchSize, svc::InfoType_AslrRegionAddress, svc::InfoType_AslrRegionSize);
    }

    ptr findAslrCongruent(size searchSize, ptr congruentTo) {
        return findMap(searchSize, svc::InfoType_AslrRegionAddress, svc::InfoType_AslrRegionSize, congruentTo, true);
    }

    ptr findStack(size searchSize) {
        return findMap(searchSize, svc::InfoType_StackRegionAddress, svc::InfoType_StackRegionSize);
    }

    Result mapRoToRw(ptr addr, size mapSize, ptr* outRw) {
        ptr srcAligned = alignDownPage(addr);
        ptrdiff ptrToAlignedDiff = addr - srcAligned;

        size uppedSize = alignUpPage(mapSize + ptrToAlignedDiff);
        ptr dest = findAslrCongruent(uppedSize, srcAligned);  // (64 KB-congruent: see findMap)

        Handle curProcess;
        HK_ABORT_UNLESS_R(svc::getProcessHandleMesosphere(&curProcess));

        // HK_TRY(svc::MapProcessMemory(dest, curProcess, srcAligned, uppedSize));
        HK_ABORT_UNLESS_R(svc::MapProcessMemory(dest, curProcess, srcAligned, uppedSize));

        *outRw = dest + ptrToAlignedDiff;

        return ResultSuccess();
    }

} // namespace hk::hook
