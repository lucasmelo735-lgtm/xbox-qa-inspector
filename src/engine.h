#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <cstdint>
#include <vector>
namespace qa {
struct Settings { int minutes=5; unsigned threads=0; unsigned ssdMiB=1024; unsigned readPasses=2; uint64_t memoryLimit=0, memoryUsed=0; bool gameMode=false; unsigned logical=0; unsigned pulseHigh=250, pulseLow=250, pulseMode=2; bool pulseRandom=false; unsigned pulseProfile=0, secondsOverride=0, ramMiB=0; bool detailedLocal=false; unsigned highIntensity=100, lowIntensity=0; bool ssdExtended=false; unsigned rasterWidth=1280; std::string monitorIp; };
struct State {
    std::atomic<bool> running{false}, stop{false}, logError{false};
    std::mutex mutex;
    std::string screen;
    std::wstring local, installed;
    std::string session="none", currentStage="IDLE", currentName="Pronto"; uint64_t sequence=0;
    void log(const std::string& text);
    void stage(const std::string& code,const std::string& name);
    std::string status();
    void trace(const std::string& text);
    std::string snapshot();
    void load();
};
// Test name: CPU, GPU, RAM, SSD, COMBINADO, COMPLETO.
void run(State& s,std::string test,Settings cfg);
}
