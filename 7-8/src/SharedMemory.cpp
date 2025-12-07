// SharedMemory.cpp
#include "SharedMemory.hpp"
#include <iostream>
#include <sys/mman.h>
#include <semaphore.h>
#include <cstring>

SharedState* SharedMemory::create(size_t numFragments) {
    if (numFragments > MAX_FRAGMENTS) return nullptr;

    SharedState* state = static_cast<SharedState*>(
        mmap(nullptr, sizeof(SharedState), PROT_READ | PROT_WRITE,
             MAP_SHARED | MAP_ANONYMOUS, -1, 0)
    );
    if (state == MAP_FAILED) return nullptr;

    if (sem_init(&state->mutex, 1, 1) != 0) {
        munmap(state, sizeof(SharedState));
        return nullptr;
    }

    state->total_fragments = numFragments;
    state->finished = false;
    for (size_t i = 0; i < numFragments; ++i) {
        std::memset(&state->fragments[i], 0, sizeof(Fragment));
        state->fragments[i].processed = false;
    }
    return state;
}

void SharedMemory::destroy(SharedState* state) {
    if (state) {
        sem_destroy(&state->mutex);
        munmap(state, sizeof(SharedState));
    }
}