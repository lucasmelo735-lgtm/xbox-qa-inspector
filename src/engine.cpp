#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <wrl/client.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <intrin.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <limits>
#include <numeric>
#include <random>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>
#include "engine.h"
#include "patterns.h"
#include "stress_shader.h"
using Microsoft::WRL::ComPtr;
using Clock=std::chrono::steady_clock;
using namespace std::chrono;
extern "C" void cpu_avx(uint32_t,uint32_t,unsigned,uint32_t*);
extern "C" void cpu_fma(unsigned,float*);
namespace qa {
namespace {
constexpr uint64_t MiB=1024ull*1024ull;
struct Cancelled{};
struct Inconclusive:std::runtime_error{using std::runtime_error::runtime_error;};
struct Integrity:std::runtime_error{using std::runtime_error::runtime_error;};
struct Handle {
    HANDLE h=INVALID_HANDLE_VALUE;
    explicit Handle(HANDLE v=INVALID_HANDLE_VALUE):h(v){}
    Handle(const Handle&)=delete; Handle& operator=(const Handle&)=delete;
    ~Handle(){close();}
    void close(){if(h!=INVALID_HANDLE_VALUE && h!=nullptr) CloseHandle(h);h=INVALID_HANDLE_VALUE;}
    explicit operator bool() const{return h!=INVALID_HANDLE_VALUE&&h!=nullptr;}
};
struct Region {
    void* p=nullptr;
    explicit Region(size_t n):p(VirtualAlloc(nullptr,n,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE)){if(!p)throw Inconclusive("Alocacao de memoria recusada pelo sistema");}
    ~Region(){if(p)VirtualFree(p,0,MEM_RELEASE);}
    Region(const Region&)=delete;Region& operator=(const Region&)=delete;
    uint32_t* words(){return static_cast<uint32_t*>(p);}
};
std::string hex(uint64_t v){std::ostringstream o;o<<"0x"<<std::uppercase<<std::hex<<v;return o.str();}
std::string num(double v){std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<v;return o.str();}
std::string utc(){SYSTEMTIME t{};GetSystemTime(&t);char buf[64];sprintf_s(buf,"%04u-%02u-%02uT%02u:%02u:%02u.%03uZ",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);return buf;}
std::string utf8(const wchar_t* w){int n=WideCharToMultiByte(CP_UTF8,0,w,-1,nullptr,0,nullptr,nullptr);if(n<=0)return "?";std::string x(n,'\0');WideCharToMultiByte(CP_UTF8,0,w,-1,&x[0],n,nullptr,nullptr);x.pop_back();return x;}
// UDP telemetry is outbound only, optional, and restricted to private IPv4.
struct LanLog {
    SOCKET sock=INVALID_SOCKET; sockaddr_in target{}; bool started=false; bool detailed=false;
    std::string status="local"; uint64_t dropped=0;
    void close(){if(sock!=INVALID_SOCKET){closesocket(sock);sock=INVALID_SOCKET;}if(started){WSACleanup();started=false;}}
    void begin(const Settings& c){
        close();detailed=c.detailedLocal;dropped=0;status="local";if(c.monitorIp.empty())return;
        WSADATA wd{};if(WSAStartup(MAKEWORD(2,2),&wd)){status="WSAStartup falhou";return;}started=true;
        target={};target.sin_family=AF_INET;target.sin_port=htons(49003);
        if(InetPtonA(AF_INET,c.monitorIp.c_str(),&target.sin_addr)!=1){status="IPv4 invalido";close();return;}
        unsigned long ip=ntohl(target.sin_addr.s_addr);
        if(!((ip>>24)==10||(ip>>20)==0xAC1||(ip>>16)==0xC0A8||(ip>>16)==0xA9FE)){status="IPv4 privado obrigatorio";close();return;}
        sock=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);u_long nonblock=1;
        if(sock==INVALID_SOCKET||ioctlsocket(sock,FIONBIO,&nonblock)==SOCKET_ERROR){status="socket falhou";close();return;}
        status="UDP "+c.monitorIp+":49003 sem ACK";
    }
    void send(const std::string& line){if(sock==INVALID_SOCKET)return;std::string p=line.substr(0,1200);if(sendto(sock,p.data(),int(p.size()),0,reinterpret_cast<sockaddr*>(&target),sizeof(target))!=int(p.size()))++dropped;}
};
LanLog lan; // accessed only with State::mutex held
Clock::duration test_duration(const Settings& cfg){return cfg.secondsOverride?duration_cast<Clock::duration>(seconds(cfg.secondsOverride)):duration_cast<Clock::duration>(minutes(cfg.minutes));}
void check(State& s){if(s.stop.load())throw Cancelled{};}
void failwin(const char* what){DWORD e=GetLastError();throw std::runtime_error(std::string(what)+" Win32="+std::to_string(e)+" ("+hex(e)+")");}
void hr(HRESULT v,const char* what){if(FAILED(v))throw std::runtime_error(std::string(what)+" HRESULT="+hex(uint32_t(v)));}
HANDLE file(const std::wstring& path,DWORD access,DWORD disposition,DWORD flags=0,DWORD share=0){CREATEFILE2_EXTENDED_PARAMETERS p{};p.dwSize=sizeof(p);p.dwFileAttributes=FILE_ATTRIBUTE_NORMAL;p.dwFileFlags=flags;return CreateFile2(path.c_str(),access,share,disposition,&p);}
void exact_write(HANDLE h,const void* p,DWORD n){DWORD k=0;if(!WriteFile(h,p,n,&k,nullptr))failwin("WriteFile");if(k!=n)throw std::runtime_error("Escrita parcial: "+std::to_string(k)+"/"+std::to_string(n));}
void exact_read(HANDLE h,void* p,DWORD n){DWORD k=0;if(!ReadFile(h,p,n,&k,nullptr))failwin("ReadFile");if(k!=n)throw std::runtime_error("Leitura parcial: "+std::to_string(k)+"/"+std::to_string(n));}
void seek(HANDLE h,uint64_t n){LARGE_INTEGER li{};li.QuadPart=n;if(!SetFilePointerEx(h,li,nullptr,FILE_BEGIN))failwin("SetFilePointerEx");}
void flush(HANDLE h){if(!FlushFileBuffers(h))failwin("FlushFileBuffers");}
uint32_t seed_now(){return uint32_t(GetTickCount64()) ^ uint32_t(duration_cast<microseconds>(Clock::now().time_since_epoch()).count());}
void report_diff(const char* kind,uint64_t byte,uint32_t exp,uint32_t got){throw Integrity(std::string(kind)+" divergencia byte="+std::to_string(byte)+" esperado="+hex(exp)+" obtido="+hex(got));}
struct Stats {
    std::vector<double> times;uint64_t bytes=0;
    void add(Clock::time_point t,uint64_t n){times.push_back(duration<double,std::milli>(Clock::now()-t).count());bytes+=n;}
    std::string summary() {if(times.empty())return "sem operacoes";double sum=std::accumulate(times.begin(),times.end(),0.0);std::sort(times.begin(),times.end());size_t p=(times.size()-1)*95/100;return "MiB="+num(double(bytes)/MiB)+" MiB/s E/S="+num((double(bytes)/MiB)/(std::max(sum,0.001)/1000))+" p95_ms="+num(times[p])+" max_ms="+num(times.back());}
};
bool avx2(bool& fma){int a[4];__cpuid(a,0);int max=a[0];fma=false;if(max<7)return false;__cpuid(a,1);bool hasFma=(a[2]&(1<<12))!=0;if(!(a[2]&(1<<27))||!(a[2]&(1<<28))||(_xgetbv(0)&6)!=6)return false;__cpuidex(a,7,0);bool ok=(a[1]&(1<<5))!=0;fma=ok&&hasFma;return ok;}
struct PulseGate {
    std::mutex m; std::condition_variable cv; unsigned mask=0, inFlight=0, readyCpu=0, readyGpu=0, readySsd=0, workers=1, intensity=100; bool done=false;
    bool enter(State& s,unsigned bit,Clock::time_point end,unsigned worker,unsigned& level) {
        std::unique_lock<std::mutex> l(m);
        while(!done&&!s.stop&&Clock::now()<end) {
            if((mask&bit)&&intensity&&(bit!=1||worker<std::max(1u,(workers*intensity+99)/100))){++inFlight;level=intensity;return true;}
            cv.wait_for(l,milliseconds(5));
        } return false;
    }
    void leave(){std::lock_guard<std::mutex> l(m);--inFlight;cv.notify_all();}
    void ready(unsigned bit){std::lock_guard<std::mutex> l(m);if(bit==1)++readyCpu;else if(bit==2)++readyGpu;else ++readySsd;cv.notify_all();}
    void finish(){std::lock_guard<std::mutex> l(m);done=true;mask=0;cv.notify_all();}
};
struct Permit {
    PulseGate* gate; unsigned level=100; bool acquired;
    Permit(PulseGate* g,State& s,unsigned bit,Clock::time_point end,unsigned worker=0):gate(g),acquired(!g||g->enter(s,bit,end,worker,level)){}
    ~Permit(){if(gate&&acquired)gate->leave();}
    explicit operator bool()const{return acquired;}
};
void cpu(State& s,const Settings& cfg,Clock::time_point end,PulseGate* gate=nullptr){
    bool fma=false;bool avx=avx2(fma);unsigned n=std::max(1u,std::min(32u,cfg.threads?cfg.threads:cfg.logical));
    s.log("CPU START workers="+std::to_string(n)+" AVX2="+(avx?"sim":"nao")+" FMA="+(fma?"sim":"nao")+"; sem medicao direta de ocupacao fisica");
    std::atomic<bool> abort{false};std::atomic<uint64_t> batches{0};std::mutex errorMutex;std::exception_ptr error;
    auto work=[&](unsigned idx){try{
        constexpr unsigned rounds=4096, cases=8;
        uint32_t seed=0x12345678u+idx*0x9e3779b9u;
        std::array<std::array<uint32_t,8>,cases> refs{};
        for(unsigned k=0;k<cases;k++)for(unsigned j=0;j<8;j++)refs[k][j]=compute_ref(k*8+j,seed,rounds);
        if(gate)gate->ready(1); unsigned k=0;while(!abort&&!s.stop&&Clock::now()<end){Permit permit(gate,s,1,end,idx);if(!permit)break;uint32_t out[8];
            if(avx)cpu_avx(k*8,seed,rounds,out);else for(unsigned j=0;j<8;j++){volatile uint32_t x=(k*8+j)^seed;for(unsigned r=0;r<rounds;r++)x=step32(x);out[j]=x;}
            for(unsigned j=0;j<8;j++)if(out[j]!=refs[k][j])report_diff("CPU worker ",j*4,refs[k][j],out[j]);
            if(fma){float floats[8];cpu_fma(rounds,floats);for(unsigned j=0;j<8;j++)if(floats[j]!=(float(j+1)+rounds*0.125f))throw Integrity("CPU FMA divergencia worker="+std::to_string(idx));}
            ++batches;k=(k+1)%cases;
        }
    }catch(...){std::lock_guard<std::mutex> lk(errorMutex);if(!error)error=std::current_exception();abort=true;if(gate)gate->finish();}};
    std::vector<std::thread> pool;try{for(unsigned i=0;i<n;i++)pool.emplace_back(work,i);}catch(...){abort=true;if(gate)gate->finish();for(auto& t:pool)t.join();throw;}
    auto next=Clock::now()+seconds(5);while(!abort&&!s.stop&&Clock::now()<end){if(gate){std::lock_guard<std::mutex> l(gate->m);if(gate->done)break;}std::this_thread::sleep_for(milliseconds(20));if(Clock::now()>=next){s.log("CPU HEARTBEAT lotes_verificados="+std::to_string(batches.load()));next=Clock::now()+seconds(5);}}
    abort=true;for(auto& t:pool)t.join();if(error)std::rethrow_exception(error);check(s);if(!batches)throw Inconclusive("CPU nao completou nenhum lote");s.log("CPU PASS lotes="+std::to_string(batches.load()));
}
void ram(State& s,const Settings& cfg,Clock::time_point end){
    uint64_t free=cfg.memoryLimit>cfg.memoryUsed?cfg.memoryLimit-cfg.memoryUsed:0;
    if(free<384*MiB)throw Inconclusive("Limite de memoria insuficiente ou indisponivel");
    size_t bytes=size_t(std::min<uint64_t>(3072*MiB,(free-256*MiB)*7/10));if(cfg.ramMiB)bytes=std::min(bytes,size_t(cfg.ramMiB)*size_t(MiB));bytes=bytes/(64*MiB)*(64*MiB);
    if(bytes<64*MiB)throw Inconclusive("RAM: orcamento menor que 64 MiB");
    s.log("RAM START alocacao="+std::to_string(bytes/MiB)+" MiB; limite do app="+std::to_string(cfg.memoryLimit/MiB)+" MiB; mapeamento fisico desconhecido");
    Region mem(bytes);auto p=mem.words();size_t count=bytes/4;uint64_t passes=0;uint32_t seed=seed_now();
    auto next=Clock::now()+seconds(5);
    for(unsigned pass=0;Clock::now()<end||passes==0;pass++){
        check(s);unsigned mode=pass%8;
        auto pattern=[&](size_t i){switch(mode){case 0:return (i&1)?0xaaaaaaaau:0x55555555u;case 1:return (i&1)?0x55555555u:0xaaaaaaaau;case 2:return data_word(i,seed);case 3:return ~data_word(i,seed);case 4:return 0u;case 5:return 0xffffffffu;case 6:return uint32_t(1u<<(i%32));default:return ~uint32_t(1u<<(i%32));}};
        s.log("RAM escrita padrao="+std::to_string(mode));
        for(size_t i=0;i<count;i++){p[i]=pattern(i);if((i&0xfffff)==0){check(s);if(Clock::now()>=next){s.log("RAM escrita MiB="+std::to_string(i*4/MiB));next=Clock::now()+seconds(5);}}}
        // Whole region is populated before verification, not write/read on a small hot cache line.
        s.log("RAM verificacao padrao="+std::to_string(mode));
        for(size_t i=0;i<count;i++){uint32_t expected=pattern(i);uint32_t actual=static_cast<volatile uint32_t*>(mem.p)[i];if(actual!=expected)report_diff("RAM",i*4,expected,actual);if((i&0xfffff)==0){check(s);if(Clock::now()>=next){s.log("RAM leitura MiB="+std::to_string(i*4/MiB));next=Clock::now()+seconds(5);}}}
        ++passes;s.log("RAM ciclo verificado="+std::to_string(passes));
    }s.log("RAM PASS ciclos="+std::to_string(passes)+" MiB por ciclo="+std::to_string(bytes/MiB));
}
void ssd(State& s,const Settings& cfg){
    s.stage("QA-001","SSD escrita sequencial");
    const DWORD block=1024*1024, block4k=4096;const unsigned blocks=cfg.ssdMiB;uint64_t bytes=uint64_t(block)*blocks;
    std::wstring path=s.local+L"\\qa_ssd_test.bin";uint32_t seed=seed_now();
    s.log("SSD START arquivo proprio LocalState; bytes="+std::to_string(bytes)+" seed="+hex(seed)+"; nenhum acesso bruto");
    // Own filename only, truncate/reuse if an interrupted run left it. Never enumerate or alter other files.
    Region writeBuf(block),readBuf(block);
    bool direct=true;Handle h(file(path,GENERIC_WRITE,CREATE_ALWAYS,FILE_FLAG_NO_BUFFERING|FILE_FLAG_WRITE_THROUGH));
    if(!h){DWORD e=GetLastError();if(e!=ERROR_INVALID_PARAMETER&&e!=ERROR_NOT_SUPPORTED&&e!=ERROR_INVALID_FUNCTION)failwin("SSD abrir escrita");direct=false;h.h=file(path,GENERIC_WRITE,CREATE_ALWAYS,FILE_FLAG_WRITE_THROUGH);if(!h)failwin("SSD abrir escrita com cache");s.log("SSD INCONCLUSIVO quanto ao bypass de cache: abertura direta recusada codigo="+std::to_string(e));}
    s.log(std::string("SSD modo escrita=")+(direct?"NO_BUFFERING + WRITE_THROUGH":"cache + WRITE_THROUGH"));
    Stats writes;auto next=Clock::now()+seconds(5);
    for(unsigned i=0;i<blocks;i++){check(s);if((i%16)==0)s.trace("SSD WRITE BEFORE offset="+std::to_string(uint64_t(i)*block));fill_words(writeBuf.words(),block/4,uint64_t(i)*block/4,seed);auto t=Clock::now();exact_write(h.h,writeBuf.p,block);writes.add(t,block);if(Clock::now()>=next){s.log("SSD WRITE offset="+std::to_string(uint64_t(i+1)*block));next=Clock::now()+seconds(5);}}
    s.log("SSD FLUSH inicio");auto ft=Clock::now();flush(h.h);s.log("SSD FLUSH ms="+num(duration<double,std::milli>(Clock::now()-ft).count())+"; "+writes.summary());h.close();s.log("SSD WRITE END dados enviados e flush concluido");
    s.stage("QA-002","SSD leitura sequencial");
    h.h=file(path,GENERIC_READ,OPEN_EXISTING,direct?FILE_FLAG_NO_BUFFERING:0);
    if(!h){DWORD e=GetLastError();if(!direct||(e!=ERROR_INVALID_PARAMETER&&e!=ERROR_NOT_SUPPORTED&&e!=ERROR_INVALID_FUNCTION))failwin("SSD reabrir leitura");direct=false;h.h=file(path,GENERIC_READ,OPEN_EXISTING);if(!h)failwin("SSD reabrir com cache");s.log("SSD leitura sem cache recusada codigo="+std::to_string(e)+"; fallback com cache");}
    LARGE_INTEGER size{};if(!GetFileSizeEx(h.h,&size))failwin("SSD tamanho");if(uint64_t(size.QuadPart)!=bytes)throw Integrity("SSD tamanho incorreto");
    std::vector<unsigned> order(blocks);std::iota(order.begin(),order.end(),0);std::mt19937 rng(seed);
    uint64_t readOps=0;auto read_one=[&](uint64_t off,DWORD n,Stats& st){check(s);if((readOps++%64)==0)s.trace("SSD READ BEFORE offset="+std::to_string(off)+" bytes="+std::to_string(n));auto t=Clock::now();seek(h.h,off);exact_read(h.h,readBuf.p,n);st.add(t,n);fill_words(writeBuf.words(),n/4,off/4,seed);size_t bad=first_mismatch(readBuf.words(),writeBuf.words(),n/4);if(bad!=n/4)report_diff("SSD",off+bad*4,writeBuf.words()[bad],readBuf.words()[bad]);if(Clock::now()>=next){s.log("SSD READ offset="+std::to_string(off)+" bytes_verificados="+std::to_string(st.bytes));next=Clock::now()+seconds(5);}};
    for(unsigned pass=0;pass<cfg.readPasses;pass++){if(pass==0)std::iota(order.begin(),order.end(),0);else std::shuffle(order.begin(),order.end(),rng);Stats read;s.stage(pass==0?"QA-002":"QA-003",pass==0?"SSD leitura sequencial":"SSD leitura aleatoria");s.log(std::string("SSD READ START ")+(pass==0?"sequencial":"aleatoria 1MiB")+" passagem="+std::to_string(pass+1));for(unsigned i:order)read_one(uint64_t(i)*block,block,read);s.log("SSD READ PASS "+read.summary());}
    Stats random4k;s.stage("QA-003","SSD leitura aleatoria 4KiB");s.log("SSD RANDOM 4KiB START 4096 operacoes QD1");std::uniform_int_distribution<uint64_t> dist(0,bytes/block4k-1);for(int i=0;i<4096;i++)read_one(dist(rng)*block4k,block4k,random4k);s.log("SSD RANDOM 4KiB PASS "+random4k.summary()+" IOPS="+num(4096.0*1000/std::max(0.001,std::accumulate(random4k.times.begin(),random4k.times.end(),0.0))));
    h.close();if(!DeleteFileW(path.c_str()))s.log("SSD AVISO arquivo de teste permaneceu: "+std::to_string(GetLastError()));
    if(!direct)throw Inconclusive("SSD dados conferem, mas leitura/escrita sem cache nao foi confirmada");s.log("SSD PASS logico: bytes conferem; sem SMART, sem setores fisicos, QD1; nao isola SSD de PCIe/RAM/SoC");
}
D3D12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE type){D3D12_HEAP_PROPERTIES h{};h.Type=type;h.CreationNodeMask=1;h.VisibleNodeMask=1;return h;}
D3D12_RESOURCE_DESC buffer(uint64_t bytes,D3D12_RESOURCE_FLAGS flags){D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=bytes;d.Height=1;d.DepthOrArraySize=1;d.MipLevels=1;d.Format=DXGI_FORMAT_UNKNOWN;d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;d.Flags=flags;return d;}
D3D12_RESOURCE_BARRIER transition(ID3D12Resource* r,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after){D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;b.Transition.pResource=r;b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;b.Transition.StateBefore=before;b.Transition.StateAfter=after;return b;}
std::atomic<bool> gpuUnsafe{false};
void gpu(State& s,Clock::time_point end,PulseGate* gate=nullptr){
    if(gpuUnsafe)throw Inconclusive("Reabra o aplicativo apos timeout da GPU antes de repetir");
    s.log("GPU START D3D12 compute; sem WARP; inicializacao");
    ComPtr<IDXGIFactory4> factory;hr(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"CreateDXGIFactory1");ComPtr<IDXGIAdapter1> chosen;ComPtr<ID3D12Device> dev;
    for(UINT i=0;;i++){ComPtr<IDXGIAdapter1> a;HRESULT e=factory->EnumAdapters1(i,&a);if(e==DXGI_ERROR_NOT_FOUND)break;hr(e,"EnumAdapters1");DXGI_ADAPTER_DESC1 desc{};hr(a->GetDesc1(&desc),"GetDesc1");if(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)continue;if(SUCCEEDED(D3D12CreateDevice(a.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)))){chosen=a;s.log("GPU adaptador="+utf8(desc.Description)+" vendor="+hex(desc.VendorId));break;}}
    if(!dev)throw Inconclusive("D3D12 hardware nao disponivel");
    D3D12_COMMAND_QUEUE_DESC qd{};qd.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;ComPtr<ID3D12CommandQueue> q;hr(dev->CreateCommandQueue(&qd,IID_PPV_ARGS(&q)),"CreateCommandQueue");
    D3D12_ROOT_PARAMETER params[2]{};params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;params[0].Descriptor.ShaderRegister=0;params[0].ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;params[1].Constants.ShaderRegister=0;params[1].Constants.Num32BitValues=4;params[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rsd{};rsd.NumParameters=2;rsd.pParameters=params;ComPtr<ID3DBlob> blob,errs;hr(D3D12SerializeRootSignature(&rsd,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&errs),"SerializeRootSignature");ComPtr<ID3D12RootSignature> rs;hr(dev->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&rs)),"CreateRootSignature");
    D3D12_COMPUTE_PIPELINE_STATE_DESC pd{};pd.pRootSignature=rs.Get();pd.CS={g_stress_shader,sizeof(g_stress_shader)};ComPtr<ID3D12PipelineState> ps;hr(dev->CreateComputePipelineState(&pd,IID_PPV_ARGS(&ps)),"CreateComputePipelineState");
    constexpr unsigned count=262144,rounds=256,variants=4;constexpr uint64_t bytes=count*4ull;
    auto hp=heap(D3D12_HEAP_TYPE_DEFAULT),rp=heap(D3D12_HEAP_TYPE_READBACK);auto bd=buffer(bytes,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS),rd=buffer(bytes,D3D12_RESOURCE_FLAG_NONE);ComPtr<ID3D12Resource> out,read;
    hr(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&bd,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,nullptr,IID_PPV_ARGS(&out)),"GPU buffer");hr(dev->CreateCommittedResource(&rp,D3D12_HEAP_FLAG_NONE,&rd,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&read)),"GPU readback");
    ComPtr<ID3D12CommandAllocator> ca;hr(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&ca)),"CreateCommandAllocator");ComPtr<ID3D12GraphicsCommandList> cl;hr(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,ca.Get(),ps.Get(),IID_PPV_ARGS(&cl)),"CreateCommandList");hr(cl->Close(),"Close inicial");ComPtr<ID3D12Fence> fence;hr(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"CreateFence");Handle event(CreateEventExW(nullptr,nullptr,0,EVENT_MODIFY_STATE|SYNCHRONIZE));if(!event)failwin("CreateEventEx");
    std::array<std::vector<uint32_t>,variants> reference;std::array<uint32_t,variants> seeds{};uint32_t seed=seed_now();for(unsigned k=0;k<variants;k++){check(s);seeds[k]=mix32(seed+k);reference[k].resize(count);for(unsigned i=0;i<count;i++)reference[k][i]=compute_ref(i,seeds[k],rounds);}
    s.log("GPU referencias CPU prontas; lanes="+std::to_string(count)+" rounds="+std::to_string(rounds));
    uint64_t batches=0,verified=0;auto next=Clock::now()+seconds(5);double sum=0;
    if(gate)gate->ready(2);while(Clock::now()<end||(!gate&&batches==0)){check(s);Permit permit(gate,s,2,end);if(!permit)break;unsigned k=unsigned(batches%variants);unsigned groups=std::max(1u,((count/256)*permit.level+99)/100),activeCount=groups*256;uint32_t constants[4]={seeds[k],rounds,activeCount,0};
        hr(ca->Reset(),"Allocator Reset");hr(cl->Reset(ca.Get(),ps.Get()),"List Reset");cl->SetComputeRootSignature(rs.Get());cl->SetComputeRootUnorderedAccessView(0,out->GetGPUVirtualAddress());cl->SetComputeRoot32BitConstants(1,4,constants,0);cl->Dispatch(groups,1,1);
        auto b=transition(out.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);cl->ResourceBarrier(1,&b);cl->CopyBufferRegion(read.Get(),0,out.Get(),0,uint64_t(activeCount)*4);b=transition(out.Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);cl->ResourceBarrier(1,&b);hr(cl->Close(),"Close");
        ID3D12CommandList* lists[]={cl.Get()};auto t=Clock::now();q->ExecuteCommandLists(1,lists);uint64_t value=batches+1;hr(q->Signal(fence.Get(),value),"GPU Signal");hr(fence->SetEventOnCompletion(value,event.h),"GPU Fence");DWORD w=WaitForSingleObjectEx(event.h,15000,FALSE);if(w!=WAIT_OBJECT_0){HRESULT reason=dev->GetDeviceRemovedReason();s.log("GPU TIMEOUT/WAIT="+std::to_string(w)+" device_reason="+hex(uint32_t(reason)));gpuUnsafe=true; // Preserve objects while commands may still be in flight. Process exit reclaims them.
            q.Detach(); ca.Detach(); cl.Detach(); fence.Detach(); out.Detach(); read.Detach(); ps.Detach(); rs.Detach(); dev.Detach(); event.h=INVALID_HANDLE_VALUE;
            throw std::runtime_error("GPU fence sem conclusao em 15s; encerre e reabra o app antes de repetir");}if(fence->GetCompletedValue()==UINT64_MAX)throw std::runtime_error("GPU device removed: "+hex(uint32_t(dev->GetDeviceRemovedReason())));sum+=duration<double,std::milli>(Clock::now()-t).count();
        D3D12_RANGE range{0,SIZE_T(bytes)};void* ptr=nullptr;hr(read->Map(0,&range,&ptr),"GPU Map");size_t bad=first_mismatch(static_cast<const uint32_t*>(ptr),reference[k].data(),activeCount);uint32_t got=bad<activeCount?static_cast<uint32_t*>(ptr)[bad]:0;D3D12_RANGE noWrite{0,0};read->Unmap(0,&noWrite);if(bad<activeCount)report_diff("GPU",bad*4,reference[k][bad],got);++batches;verified+=activeCount;
        if(Clock::now()>=next){s.log("GPU HEARTBEAT dispatches="+std::to_string(batches)+" media fila+copia ms="+num(sum/batches));next=Clock::now()+seconds(5);}
    }if(!batches)throw Inconclusive("GPU nao completou nenhum lote");s.log("GPU PASS dispatches="+std::to_string(batches)+" resultados="+std::to_string(verified)+"; compute, nao rasterizacao completa");
}
void combined(State& s,const Settings& cfg,Clock::time_point end){
    PulseGate gate;gate.mask=3;gate.workers=std::max(1u,std::min(32u,cfg.threads?cfg.threads:cfg.logical));
    std::exception_ptr e,g;
    std::thread t([&]{try{cpu(s,cfg,end,&gate);}catch(...){e=std::current_exception();gate.finish();}});
    try{gpu(s,end,&gate);}catch(...){g=std::current_exception();gate.finish();}
    // The CPU and GPU share the deadline, not the user's cancellation flag.
    t.join();gate.finish();if(g)std::rethrow_exception(g);if(e)std::rethrow_exception(e);check(s);
}
void ssd_pulse(State& s,Clock::time_point end,PulseGate& gate){
    constexpr unsigned blocks=64;constexpr DWORD size=1024*1024;auto path=s.local+L"\\qa_pulse_test.bin";
    struct Cleanup{std::wstring p;~Cleanup(){DeleteFileW(p.c_str());}} cleanup{path};
    Region a(size),b(size);uint32_t seed=seed_now();
    s.log("SSD PULSE PREP 64 MiB, escrita unica");
    Handle h(file(path,GENERIC_WRITE,CREATE_ALWAYS,FILE_FLAG_WRITE_THROUGH));
    if(!h)failwin("SSD pulse create");
    for(unsigned i=0;i<blocks;i++){check(s);fill_words(a.words(),size/4,uint64_t(i)*size/4,seed);exact_write(h.h,a.p,size);}flush(h.h);h.close();
    bool direct=true;h.h=file(path,GENERIC_READ,OPEN_EXISTING,FILE_FLAG_NO_BUFFERING);
    if(!h){direct=false;h.h=file(path,GENERIC_READ,OPEN_EXISTING);if(!h)failwin("SSD pulse open");s.log("SSD PULSE leitura com cache; cobertura reduzida");}
    uint64_t reads=0;std::mt19937 rng(seed);gate.ready(4);
    while(Clock::now()<end&&!s.stop){Permit permit(&gate,s,4,end);if(!permit)break;unsigned i=rng()%blocks;uint64_t off=uint64_t(i)*size;seek(h.h,off);exact_read(h.h,b.p,size);fill_words(a.words(),size/4,off/4,seed);auto bad=first_mismatch(a.words(),b.words(),size/4);if(bad!=size/4)report_diff("SSD pulse",off+bad*4,a.words()[bad],b.words()[bad]);++reads;}
    check(s);if(!reads)throw Inconclusive("SSD pulse sem leituras");s.log("SSD PULSE leituras="+std::to_string(reads));if(!direct)throw Inconclusive("SSD pulse sem leitura direta confirmada");
}
void transient(State& s,const Settings& cfg){
    PulseGate gate;
    const unsigned mode=cfg.pulseMode;
    const bool useCpu=mode!=1, useGpu=mode!=0,useSsd=mode==4;
    const unsigned workers=std::max(1u,std::min(32u,cfg.threads?cfg.threads:cfg.logical));
    gate.workers=workers;const auto workerEnd=Clock::now()+test_duration(cfg)+minutes(3);
    std::mutex em;std::exception_ptr error;
    auto record=[&]{std::lock_guard<std::mutex> l(em);if(!error)error=std::current_exception();gate.finish();};
    std::thread ct,gt,st;
    try{
        if(useCpu)ct=std::thread([&]{try{cpu(s,cfg,workerEnd,&gate);}catch(...){record();}});
        if(useGpu)gt=std::thread([&]{try{gpu(s,workerEnd,&gate);}catch(...){record();}});
        if(useSsd)st=std::thread([&]{try{ssd_pulse(s,workerEnd,gate);}catch(...){record();}});
        {
            std::unique_lock<std::mutex> l(gate.m);
            const auto limit=Clock::now()+seconds(120);
            while(!gate.done&&!s.stop&&Clock::now()<limit&&((useCpu&&gate.readyCpu<workers)||(useGpu&&!gate.readyGpu)||(useSsd&&!gate.readySsd)))gate.cv.wait_for(l,milliseconds(20));
            if(!gate.done&&!s.stop&&((useCpu&&gate.readyCpu<workers)||(useGpu&&!gate.readyGpu)||(useSsd&&!gate.readySsd)))throw Inconclusive("Timeout preparando carga pulsada");
        }
        const auto begin=Clock::now(),end=begin+test_duration(cfg);
        const uint32_t seed=seed_now();std::mt19937 rng(seed);std::uniform_int_distribution<unsigned> randomMs(50,5000);
        uint64_t cycles=0;double maxDrain=0;unsigned overruns=0;
        auto nextLog=Clock::now();
        auto phase=[&](unsigned mask,unsigned ms,unsigned level,const std::string& label,bool report)->bool{
            const auto start=Clock::now();
            std::unique_lock<std::mutex> l(gate.m);
            if(gate.done||s.stop||start>=end)return false;
            auto edge="EDGE APPLY ciclo="+std::to_string(cycles)+" fase="+label+" mask="+std::to_string(mask)+" level="+std::to_string(level)+" ms="+std::to_string(ms);if(report)s.log(edge);else s.trace(edge);
            const auto until=Clock::now()+milliseconds(ms);gate.mask=mask;gate.intensity=level;gate.cv.notify_all();
            while(!gate.done&&!s.stop&&Clock::now()<until&&Clock::now()<end)gate.cv.wait_for(l,milliseconds(2));
            auto off="EDGE REMOVE ciclo="+std::to_string(cycles)+" fase="+label+" pendentes="+std::to_string(gate.inFlight);if(report)s.log(off);else s.trace(off);gate.mask=0;gate.cv.notify_all();
            const auto drainStart=Clock::now();
            while(gate.inFlight&&!gate.done&&!s.stop&&Clock::now()-drainStart<seconds(16))gate.cv.wait_for(l,milliseconds(2));
            if(gate.inFlight&&!gate.done&&!s.stop)throw std::runtime_error("Timeout drenando carga");
            double drain=duration<double,std::milli>(Clock::now()-drainStart).count();maxDrain=std::max(maxDrain,drain);if(drain>ms*0.2)++overruns;
            s.trace("EDGE DRAIN ciclo="+std::to_string(cycles)+" fase="+label+" ms="+num(drain)+" pendentes="+std::to_string(gate.inFlight));
            return !gate.done&&!s.stop;
        };
        s.log("TRANSIENT START modo="+std::to_string(mode)+" high_ms="+std::to_string(cfg.pulseHigh)+" low_ms="+std::to_string(cfg.pulseLow)+" perfil="+std::to_string(cfg.pulseProfile)+" seed="+std::to_string(seed)+"; tempos solicitados, nao corrente medida");
        while(Clock::now()<end&&!s.stop){
            unsigned hi=cfg.pulseHigh,lo=cfg.pulseLow,high=cfg.highIntensity,low=cfg.lowIntensity;
            double fraction=std::min(0.999,std::max(0.0,duration<double>(Clock::now()-begin).count()/std::max(0.001,duration<double>(end-begin).count())));
            if(cfg.pulseRandom||cfg.pulseProfile==1){hi=randomMs(rng);lo=randomMs(rng);}
            else if(cfg.pulseProfile==2){static const unsigned sweep[]={5000,1000,500,250,100,50};hi=lo=sweep[std::min(5,int(fraction*6))];}
            else if(cfg.pulseProfile==3){hi=std::min(hi,250u);lo=std::max(lo,1000u);}
            else if(cfg.pulseProfile==4){hi=std::max(hi,1000u);lo=std::min(lo,250u);}
            else if(cfg.pulseProfile==5){high=std::max(1u,high*unsigned(1+std::min(4,int(fraction*5)))/5);}
            low=std::min(low,high);
            bool report=Clock::now()>=nextLog;
            if(report)s.log("TRANSIENT CHECKPOINT ciclo="+std::to_string(cycles)+" fase=HIGH hi_ms="+std::to_string(hi)+" lo_ms="+std::to_string(lo));
            unsigned mask=mode==0?1:mode==1?2:mode==3?1:mode==4?7:3;
            if(!phase(mask,hi,high,"HIGH",report))break;
            if(report)s.log("TRANSIENT CHECKPOINT ciclo="+std::to_string(cycles)+" fase="+(mode==3?std::string("GPU"):std::string("LOW")));
            if(!phase(mode==3?2:(low?mask:0),lo,mode==3?high:low,mode==3?"GPU":"LOW",report))break;
            ++cycles;if(report)nextLog=Clock::now()+seconds(2);
        }
        gate.finish();if(ct.joinable())ct.join();if(gt.joinable())gt.join();if(st.joinable())st.join();if(error)std::rethrow_exception(error);check(s);
        if(!cycles)throw Inconclusive("Nenhum ciclo completo");
        s.log("TRANSIENT ciclos="+std::to_string(cycles)+" max_drain_ms="+num(maxDrain)+" fases_com_atraso="+std::to_string(overruns)+"; checkpoints amostrados, nao identificam necessariamente a ultima borda");
        if(overruns)throw Inconclusive("Tempos de drenagem excederam 20% da fase em pelo menos um ciclo; verifique a carga no osciloscopio");
    }catch(...){gate.finish();if(ct.joinable())ct.join();if(gt.joinable())gt.join();if(st.joinable())st.join();throw;}
}
void idle(State& s,Clock::time_point end){s.log("IDLE START sem carga artificial");auto next=Clock::now();while(Clock::now()<end){check(s);if(Clock::now()>=next){s.log("IDLE HEARTBEAT");next=Clock::now()+seconds(5);}std::this_thread::sleep_for(milliseconds(100));}check(s);s.log("IDLE PASS");}
} // anonymous
void State::stage(const std::string& code,const std::string& name){{std::lock_guard<std::mutex> lock(mutex);currentStage=code;currentName=name;}log("STAGE START "+code+" "+name);}
std::string State::status(){std::lock_guard<std::mutex> lock(mutex);return currentStage+" | "+currentName+" | Monitor: "+lan.status;}
void State::trace(const std::string& msg){bool detail=false;{std::lock_guard<std::mutex> lock(mutex);detail=lan.detailed;if(!detail&&lan.sock!=INVALID_SOCKET)lan.send(utc()+" session="+session+" stage="+currentStage+" seq="+std::to_string(++sequence)+" "+msg+"\r\n");}if(detail)log(msg);}
void State::log(const std::string& msg){std::lock_guard<std::mutex> lock(mutex);std::string line=utc()+" session="+session+" stage="+currentStage+" seq="+std::to_string(++sequence)+" "+msg+"\r\n";lan.send(line);screen+=line;if(screen.size()>16000)screen.erase(0,screen.size()-12000);Handle h(file(local+L"\\qa_log.txt",GENERIC_WRITE,OPEN_ALWAYS,FILE_FLAG_WRITE_THROUGH,FILE_SHARE_READ|FILE_SHARE_WRITE));if(!h){logError=true;return;}LARGE_INTEGER zero{};if(!SetFilePointerEx(h.h,zero,nullptr,FILE_END)){logError=true;return;}DWORD n=0;if(!WriteFile(h.h,line.data(),DWORD(line.size()),&n,nullptr)||n!=line.size()||!FlushFileBuffers(h.h))logError=true;}
std::string State::snapshot(){std::lock_guard<std::mutex> lock(mutex);return screen;}
void State::load(){std::lock_guard<std::mutex> lock(mutex);Handle h(file(local+L"\\qa_log.txt",GENERIC_READ,OPEN_EXISTING,0,FILE_SHARE_READ|FILE_SHARE_WRITE));if(!h)return;LARGE_INTEGER len{};if(!GetFileSizeEx(h.h,&len))return;uint64_t start=len.QuadPart>12000?uint64_t(len.QuadPart)-12000:0;LARGE_INTEGER p{};p.QuadPart=start;if(!SetFilePointerEx(h.h,p,nullptr,FILE_BEGIN))return;std::vector<char> b(size_t(len.QuadPart-start)+1);DWORD n=0;if(ReadFile(h.h,b.data(),DWORD(b.size()-1),&n,nullptr))screen.assign(b.data(),n);auto a=screen.rfind("SESSION START"),z=screen.rfind("SESSION END");if(a!=std::string::npos&&(z==std::string::npos||a>z))screen+="\r\nAVISO: sessao anterior sem encerramento registrado (queda, travamento, suspensao ou encerramento forcado).\r\n";else if(a==std::string::npos&&z==std::string::npos&&!screen.empty())screen+="\r\nAVISO: trecho final sem encerramento; consulte o log completo.\r\n";}
void run(State& s,std::string test,Settings cfg){
    std::string result="PASS";s.logError=false;bool partial=false;
    {std::lock_guard<std::mutex> lock(s.mutex);s.session=utc()+"-"+std::to_string(GetTickCount64());s.sequence=0;s.currentStage="INIT";s.currentName=test;lan.begin(cfg);}
    try{s.log("SESSION START "+test+" minutos_por_etapa="+std::to_string(cfg.minutes)+" logical="+std::to_string(cfg.logical)+" gameMode="+(cfg.gameMode?"sim":"nao/nao confirmado")+" memory_limit_MiB="+std::to_string(cfg.memoryLimit/MiB));
        auto deadline=[&]{return Clock::now()+test_duration(cfg);};
        auto stage=[&](const std::string& code,const std::string& name,auto task){check(s);s.stage(code,name);try{task();check(s);s.log("STAGE END "+code+" PASS");}catch(const Inconclusive& e){s.log("STAGE END "+code+" INCONCLUSIVO "+e.what());if(test!="COMPLETO"&&test!="POWER_AUTO")throw;partial=true;}catch(const Cancelled&){s.log("STAGE END "+code+" CANCELADO");throw;}catch(...){s.log("STAGE END "+code+" ERRO");throw;}};
        if(test=="TRANSIENT")stage("QA-010","Transiente",[&]{transient(s,cfg);});
        if(test=="SSD"||test=="COMPLETO")stage("QA-SSD","SSD",[&]{ssd(s,cfg);});
        if(test=="CPU"||test=="COMPLETO")stage("QA-004","CPU",[&]{cpu(s,cfg,deadline());});
        if(test=="RAM"||test=="COMPLETO")stage("QA-005","RAM",[&]{ram(s,cfg,deadline());});
        if(test=="GPU"||test=="COMPLETO")stage("QA-006","GPU compute",[&]{gpu(s,deadline());});
        if(test=="COMBINADO"||test=="COMPLETO")stage("QA-009","CPU + GPU",[&]{combined(s,cfg,deadline());});
        if(test=="POWER_AUTO"||test=="COMPLETO"){
            const char* names[]={"CPU pulsada","GPU pulsada","CPU + GPU","CPU / GPU alternadas","Progressiva","Varredura","Picos curtos","Retirada","Aleatoria","CPU + GPU + SSD"};
            for(unsigned n=1;n<=10;n++){
                Settings p=cfg;p.secondsOverride=n==6?60:30;p.pulseRandom=false;p.pulseProfile=0;p.pulseMode=2;p.pulseHigh=p.pulseLow=100;p.highIntensity=100;p.lowIntensity=0;
                if(n==1)p.pulseMode=0;if(n==2)p.pulseMode=1;if(n==4)p.pulseMode=3;if(n==10)p.pulseMode=4;
                if(n==5)p.pulseProfile=5;if(n==6)p.pulseProfile=2;if(n==7)p.pulseProfile=3;if(n==8)p.pulseProfile=4;if(n==9)p.pulseProfile=1;
                stage("QA-010-"+std::string(n<10?"0":"")+std::to_string(n),names[n-1],[&]{transient(s,p);});
            }
        }
        if(test=="IDLE"||test=="COMPLETO")stage("QA-011","Repouso",[&]{idle(s,test=="COMPLETO"?Clock::now()+seconds(30):deadline());});
        if(test=="BURNIN"){
            auto end=deadline();unsigned n=0;
            while(Clock::now()<end){check(s);++n;auto limit=[&]{return std::min(end,Clock::now()+seconds(60));};
                stage("QA-009","Burn-in combinado "+std::to_string(n),[&]{combined(s,cfg,limit());});
                if(Clock::now()>=end)break;
                stage("QA-011","Burn-in repouso "+std::to_string(n),[&]{idle(s,limit());});
                if(end-Clock::now()<seconds(5))break;
                Settings p=cfg;p.secondsOverride=unsigned(std::max<int64_t>(1,std::min<int64_t>(60,duration_cast<seconds>(end-Clock::now()).count())));p.pulseMode=2;p.pulseProfile=1;p.pulseRandom=false;
                stage("QA-010","Burn-in transientes "+std::to_string(n),[&]{transient(s,p);});
            }
        }
        if(partial)result="INCONCLUSIVO_PARCIAL";
    }catch(const Cancelled&){result="CANCELADO";}catch(const Inconclusive& e){result="INCONCLUSIVO";s.log(e.what());}catch(const Integrity& e){result="FALHA_INTEGRIDADE";s.log(e.what());}catch(const std::exception& e){result="ERRO_EXECUCAO";s.log(e.what());}catch(...){result="ERRO_DESCONHECIDO";}
    s.log("SESSION END "+result+"; PASS significa somente cobertura executada");{std::lock_guard<std::mutex> lock(s.mutex);s.currentName=result;lan.close();}s.running=false;
}
} // namespace qa
