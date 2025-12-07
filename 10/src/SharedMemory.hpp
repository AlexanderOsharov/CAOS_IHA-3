// SharedMemory.hpp
#pragma once
#include <sys/mman.h>
#include <semaphore.h>
#include <cstring>
#include <vector>
#include <cstdint>

constexpr size_t MAX_FRAGMENTS = 256;
constexpr size_t MAX_FRAGMENT_BYTES = 256; // байт
constexpr size_t MAX_ENCRYPTED_LEN = MAX_FRAGMENT_BYTES * 4;

struct Fragment {
    uint8_t original[MAX_FRAGMENT_BYTES];
    char encrypted[MAX_ENCRYPTED_LEN + 1];
    size_t size;
    volatile bool processed;
    pid_t worker_pid;
};

struct SharedState {
    sem_t mutex;
    size_t total_fragments;
    volatile bool finished;
    Fragment fragments[MAX_FRAGMENTS];
};

class SharedMemory {
public:
    static SharedState* create(size_t numFragments);
    static void destroy(SharedState* state);
};