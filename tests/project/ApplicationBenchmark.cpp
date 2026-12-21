// Task-owned benchmark, never included in an application recipient.
#include "Application.h"
#include "Host.h"
#include "LuiProject.h"
#include <nlohmann/json.hpp>
#include <chrono>
#include <fstream>
#include <iostream>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#endif
using Json=nlohmann::json;
using namespace Lui::Project;
using Clock=std::chrono::steady_clock;
static bool MeasureHeaps=false;
static Json Memory() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX Value{};Value.cb=sizeof(Value);
    if(!GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&Value),sizeof(Value))) throw std::runtime_error("MemoryQuery");
    Json Result{{"Resident",Value.WorkingSetSize},{"PeakResident",Value.PeakWorkingSetSize},{"Private",Value.PrivateUsage}};
    if(MeasureHeaps) {
        HANDLE Heaps[64]{};const auto Count=GetProcessHeaps(64,Heaps);uint64_t Busy=0,Blocks=0;bool Complete=Count>0 && Count<=64;
        for(DWORD Index=0;Index<Count && Index<64;++Index) {
            if(!HeapLock(Heaps[Index])) {Complete=false;continue;}
            PROCESS_HEAP_ENTRY Entry{};
            while(HeapWalk(Heaps[Index],&Entry)) if(Entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) {Busy+=Entry.cbData;++Blocks;}
            if(GetLastError()!=ERROR_NO_MORE_ITEMS) Complete=false;
            HeapUnlock(Heaps[Index]);
        }
        Result["HeapBusyBytes"]=Busy;Result["HeapBusyBlocks"]=Blocks;Result["HeapWalkComplete"]=Complete;
    }
    return Result;
#else
    rusage Usage{};getrusage(RUSAGE_SELF,&Usage);std::ifstream File("/proc/self/statm");uint64_t Virtual=0,Resident=0;File>>Virtual>>Resident;
    return {{"Resident",Resident*uint64_t(sysconf(_SC_PAGESIZE))},{"PeakResident",uint64_t(Usage.ru_maxrss)*1024}};
#endif
}
static double Milliseconds(Clock::time_point Start) {return std::chrono::duration<double,std::milli>(Clock::now()-Start).count();}
int main(int Count,char** Arguments) {
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
#endif
    try {
        if(Count<4) throw std::runtime_error("Mode Input Metrics [Signature PublicKey]");
        const std::string Mode=Arguments[1];const bool Metrics=std::string(Arguments[3])=="1";
        MeasureHeaps=Metrics;
        if(Mode!="source" && Mode!="compiled" && Mode!="package" && Mode!="development") throw std::runtime_error("Mode");
        Json Report{{"Mode",Mode},{"MetricsEnabled",Metrics},{"Baseline",Memory()}};
        std::string Error;Options Profile;if(Mode!="development") {Profile.Optimization=2;Profile.Debug=0;}
        const auto Started=Clock::now();std::shared_ptr<const CompiledSnapshot> Snapshot;
        if(Mode=="package") {
            if(Count!=6) throw std::runtime_error("PublisherArguments");
            ApplicationTrust Trust;Trust.PublicKey=ReadPublisherKey(std::filesystem::u8path(Arguments[5]));
            if(Metrics) Report["PackagePhases"]["PublisherKeyRead"]={{"Memory",Memory()},{"Milliseconds",Milliseconds(Started)}};
            std::ifstream File(std::filesystem::u8path(Arguments[4]),std::ios::binary);Trust.Signature={std::istreambuf_iterator<char>(File),{}};
            std::function<void(std::string_view)> Observe;
            if(Metrics) Observe=[&](std::string_view Phase) {
                Report["PackagePhases"][std::string(Phase)]={{"Memory",Memory()},{"Milliseconds",Milliseconds(Started)}};
            };
            Snapshot=LoadApplication(std::filesystem::u8path(Arguments[2]),Trust,Error,Observe);
        } else {
            auto Sources=Prepare(std::filesystem::u8path(Arguments[2]),Profile,Error);
            if(!Sources) throw std::runtime_error(Error);
            Report["CaptureMilliseconds"]=Milliseconds(Started);Report["Captured"]=Memory();
            const auto Compiling=Clock::now();Snapshot=Compile(std::move(Sources),Profile,Error);
            Report["CompileMilliseconds"]=Milliseconds(Compiling);
        }
        if(!Snapshot) throw std::runtime_error(Error);
        Report["PreparationMilliseconds"]=Milliseconds(Started);Report["Prepared"]=Memory();
        uint64_t SourceBytes=0,SourceCapacity=0,ArtifactBytes=0,ArtifactCapacity=0;
        for(const auto& Pair:Snapshot->GetSources().GetSources()) {SourceBytes+=Pair.second.Bytes.size();SourceCapacity+=Pair.second.Bytes.capacity();}
        for(const auto& Pair:Snapshot->GetArtifacts()) {ArtifactBytes+=Pair.second.Bytes.size();ArtifactCapacity+=Pair.second.Bytes.capacity();}
        Report["Storage"]={{"SourceBytes",SourceBytes},{"SourceCapacity",SourceCapacity},{"BytecodeBytes",ArtifactBytes},
            {"BytecodeCapacity",ArtifactCapacity},{"ArchiveBytes",Snapshot->GetApplication()?Snapshot->GetApplication()->GetBytes():0},
            {"DescriptorBytes",Snapshot->GetDescriptor().size()},{"AdmissionRetainedBytes",Snapshot->GetRetainedBytes()},
            {"Modules",Snapshot->GetArtifacts().size()},{"CompiledDigest",Snapshot->GetDigest()}};
        LuiProject* Project=WrapProject(Snapshot);Snapshot.reset();
        const auto Running=Clock::now();LuiDiagnosticPolicyV1 Policy{sizeof(Policy),1,LUI_DIAGNOSTICS_RESTRICTED,0};
        auto* Runtime=Lui_CreateWithPolicy(&Policy);if(!Runtime) throw std::runtime_error("Runtime");
        // Assets are registered by the same trusted host contract in every mode.
        LuiProjectSummaryV1 Summary{sizeof(Summary),1};if(!Lui_ProjectGetSummary(Project,&Summary)) throw std::runtime_error("Summary");
        const auto Descriptor=Json::parse(Summary.Descriptor);
        for(const auto& Asset:Descriptor.at("Manifest").at("Assets"))
            if(!Lui_RegisterAsset(Runtime,Asset.get<std::string>().c_str())) throw std::runtime_error("Asset");
        LuiProjectRunOptionsV1 Run{sizeof(Run),1,Metrics?LUI_PROJECT_RUN_MODULE_METRICS:0u};
        if(!Lui_RunProject(Runtime,Project,&Run)) throw std::runtime_error(Lui_GetLastError(Runtime));
        Report["VmRunMilliseconds"]=Milliseconds(Running);Report["StartupMilliseconds"]=Mode=="compiled"?Milliseconds(Running):Milliseconds(Started);
        Report["Executed"]=Memory();
        if(Metrics) {
            LuiProjectModuleMetricsV1 Value{sizeof(Value),1};if(!Lui_ProjectGetModuleMetricsV1(Runtime,&Value)) throw std::runtime_error("Metrics");
            Report["ModuleMetrics"]={{"ResolveCalls",Value.ResolveCalls},{"CacheHits",Value.CacheHits},{"LoadedModules",Value.LoadedModules},
                {"ResolveNanoseconds",Value.ResolveNanoseconds},{"LoadNanoseconds",Value.LoadNanoseconds}};
        }
        Lui_Destroy(Runtime);Report["AfterVmDestroy"]=Memory();Lui_ProjectRelease(Project);Report["AfterRelease"]=Memory();
        std::cout<<Report.dump()<<std::endl;return 0;
    } catch(const std::exception& Error) {std::cerr<<"[LUI:ApplicationBenchmark] "<<Error.what()<<std::endl;return 1;}
}
