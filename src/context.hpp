#pragma once

#include "type.h"
#include "memory.hpp"
#include "hart.hpp"
#include "elf.hpp"
#include <string>
#include <map>
#include <vector>
#include <set>
#include <tuple>
#include "coherency.hpp"
#include "config.hpp"

class Context{
public:
    RvlsConfig config;
    Memory memory;
    std::map<int, Hart> harts;
    std::map<u32, CpuMemoryView> cpuMemoryViews;
    std::vector<TracePteCas> pteCasHistory;
    std::vector<TracePteCas> pteCasEvents;
    std::map<u64, TracePteState> pteCasStates;
    std::set<std::tuple<u32, u32, u64>> pteCasIdentities;
    FILE *spikeLogs;
    u64 time = 0xFFFFFFFFFFFFFFFF;
    std::string lastErrorMessage;

    void loadElf(std::string path, u64 offset);
    void loadBin(std::string path, u64 offset);
    void loadBytes(u64 offset, u32 length, u8* bytes);
    void cpuMemoryViewNew(u32 id, u64 readIds, u64 writeIds);
    void rvNew(u32 hartId, const RvlsCpuConfig &cpuConfig, u32 viewId, FILE *logs);
    void mmuPteCas(u32 hartId, u32 sourceId, u64 attemptId, u64 observedCycle, u64 address, u32 length, u64 expected, u64 desired, u64 observed, bool error, bool updated);
    void checkFinalState();
    void close();
    void print();
};
