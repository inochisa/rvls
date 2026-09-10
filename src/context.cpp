#include "context.hpp"

#include <algorithm>

void Context::loadElf(std::string path, u64 offset){
    auto elf = new Elf(path.c_str());
    elf->visitBytes([&](u8 data, u64 address) {
        memory.write(address+offset, 1, &data);
    });
}


void Context::loadBin(std::string path, u64 offset){
    memory.loadBin(path, offset);
}

void Context::loadBytes(u64 offset, u32 length, u8* bytes){
    memory.write(offset, length, bytes);
}


void Context::cpuMemoryViewNew(u32 id, u64 readIds, u64 writeIds){
    cpuMemoryViews.try_emplace(id, *this, memory, readIds, writeIds);
}

void Context::rvNew(u32 hartId, const RvlsCpuConfig &cpuConfig, u32 viewId, FILE *logs){
    auto& view = cpuMemoryViews.at(viewId);
    auto [iter, inserted] = harts.try_emplace(hartId, *this, hartId, cpuConfig, &view, logs);
    view.bindHartId(hartId);
    if (!inserted) return;
    auto &hart = iter->second;
    if(config.spikeDebug) hart.proc->debug = true;
    if(config.spikeLogCommit) hart.proc->enable_log_commits();
}

void Context::mmuPteCas(u32 hartId, u32 sourceId, u64 attemptId, u64 observedCycle, u64 address, u32 length, u64 expected, u64 desired, u64 observed, bool error, bool updated){
    assertTrue(*this, hartId, "PTE CAS event has an invalid width\n", length == 4 || length == 8);
    assertTrue(*this, hartId, "PTE CAS event is misaligned\n", (address & (length - 1)) == 0);
    const auto identity = std::make_tuple(hartId, sourceId, attemptId);
    assertTrue(*this, hartId, "duplicate PTE CAS event\n",
               pteCasIdentities.insert(identity).second);
    TracePteCas event;
    event.hartId = hartId;
    event.sourceId = sourceId;
    event.attemptId = attemptId;
    event.observedCycle = observedCycle;
    event.address = address;
    event.length = length;
    memcpy(event.expected, &expected, length);
    memcpy(event.desired, &desired, length);
    memcpy(event.observed, &observed, length);
    event.error = error;
    event.updated = updated;
    pteCasHistory.push_back(event);
    bool redundantMismatch = false;
    if(!updated && !error) {
        assertTrue(*this, hartId, "PTE CAS mismatch did not observe a changed PTE\n", memcmp(event.observed, event.expected, length));
        auto existing = pteCasStates.find(address);
        redundantMismatch = existing != pteCasStates.end() &&
                            existing->second.length == length &&
                            existing->second.observedCycle <= observedCycle &&
                            !memcmp(existing->second.bytes, event.observed, length);
    } else if(updated && !error) {
        assertTrue(*this, hartId, "successful PTE CAS observed an unexpected PTE\n", !memcmp(event.observed, event.expected, length));
    }
    if(!error) {
        auto existing = pteCasStates.find(address);
        if(existing != pteCasStates.end()) {
            assertEq(*this, hartId, "PTE CAS state length\n", existing->second.length, length);
            assertTrue(*this, hartId, "PTE CAS state time moved backwards\n", existing->second.observedCycle <= observedCycle);
        }
        TracePteState state;
        state.observedCycle = observedCycle;
        state.address = address;
        state.length = length;
        memcpy(state.bytes, updated ? event.desired : event.observed, length);
        pteCasStates[address] = state;
    }
    if(updated && !error) {
        // A committed terminal state makes already-arrived loser mismatches
        // architecturally redundant.  They remain in pteCasHistory and in the
        // raw trace, but must not leak into a later software-created PTE epoch.
        // An updated-but-failed terminal did not write the PTE and is not a winner.
        pteCasEvents.erase(
            std::remove_if(pteCasEvents.begin(), pteCasEvents.end(),
                [&](const TracePteCas &pending) {
                    return !pending.updated && !pending.error &&
                           pending.address == address &&
                           pending.length == length &&
                           !memcmp(pending.observed, event.desired, length);
                }),
            pteCasEvents.end());
    }
    if(!redundantMismatch) pteCasEvents.push_back(event);
}

void Context::checkFinalState() {
    for(const auto& [hartId, hart] : harts){
        hart.checkFinalState();
    }
    if(!pteCasEvents.empty()) {
        const auto &event = pteCasEvents.front();
        failure(*this, event.hartId, "unconsumed PTE CAS event at final drain: source=%u attempt=%lu address=0x%016lx length=%u error=%u updated=%u depth=%lu\n", event.sourceId, event.attemptId, event.address, event.length, event.error, event.updated, pteCasEvents.size());
    }
}

void Context::close(){
    for(auto& [hartId, hart]: harts){
        hart.close();
    }
}

void Context::print(){
    if(time != 0xFFFFFFFFFFFFFFFF){
        printf("time >= %ld\n", time);
    }
}
