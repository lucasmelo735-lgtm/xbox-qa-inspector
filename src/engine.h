#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <cstdint>
#include <vector>
namespace qa {
struct Settings { int minutes=5; unsigned threads=0; unsigned ssdMiB=1024; unsigned readPasses=2; uint64_t memoryLimit=0, memoryUsed=0; bool gameMode=false; unsigned logical=0; unsigned pulseHigh=250, pulseLow=250, pulseMode=2; bool pulseRandom=false; };
struct State {
    std::atomic<bool> running{false}, stop{false}, logError{false};
    std::mutex mutex;
    std::string screen;
    std::wstring local, installed;
    void log(const std::string& text);
    std::string snapshot();
    void load();
};
// Test name: CPU, GPU, RAM, SSD, COMBINADO, COMPLETO.
void run(State& s,std::string test,Settings cfg);
}
