#include "Application.h"
#include "LuiProject.h"
#include <miniz.h>
#include <nlohmann/json.hpp>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace Fs = std::filesystem;
using Json = nlohmann::json;
using namespace Lui::Project;
static void Check(bool Value, const char* Code) { if (!Value) throw std::runtime_error(Code); }
static void Check(bool Value, const std::string& Code) { if (!Value) throw std::runtime_error(Code); }
static void Write(const Fs::path& Path, const std::string& Bytes) {
    Fs::create_directories(Path.parent_path()); std::ofstream File(Path, std::ios::binary);
    File.write(Bytes.data(), Bytes.size()); Check(bool(File), "FixtureWrite");
}
static std::string Read(const Fs::path& Path) {
    std::ifstream File(Path, std::ios::binary); return {std::istreambuf_iterator<char>(File), {}};
}
static void Keys(const Fs::path& Root) {
    auto* Generator = EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519, nullptr); EVP_PKEY* Key = nullptr;
    Check(Generator && EVP_PKEY_keygen_init(Generator) == 1 && EVP_PKEY_keygen(Generator, &Key) == 1, "KeyGeneration");
    auto* Private = BIO_new(BIO_s_mem()); auto* Public = BIO_new(BIO_s_mem());
    Check(PEM_write_bio_PrivateKey(Private, Key, nullptr, nullptr, 0, nullptr, nullptr) == 1 &&
        PEM_write_bio_PUBKEY(Public, Key) == 1, "KeyEncoding");
    char* Bytes = nullptr; auto Length = BIO_get_mem_data(Private, &Bytes); Write(Root/"Private.pem", {Bytes, size_t(Length)});
    Length = BIO_get_mem_data(Public, &Bytes); Write(Root/"Publisher.pem", {Bytes, size_t(Length)});
    BIO_free(Private); BIO_free(Public); EVP_PKEY_free(Key); EVP_PKEY_CTX_free(Generator);
}
static std::map<std::string, std::string> Members(const Fs::path& Path) {
    auto Bytes = Read(Path); mz_zip_archive Zip{};
    Check(mz_zip_reader_init_mem(&Zip, Bytes.data(), Bytes.size(), 0), "ZipRead");
    std::map<std::string, std::string> Result;
    for (unsigned Index = 0; Index < mz_zip_reader_get_num_files(&Zip); ++Index) {
        mz_zip_archive_file_stat Stat{}; Check(mz_zip_reader_file_stat(&Zip, Index, &Stat), "ZipStat");
        std::string Data(size_t(Stat.m_uncomp_size), '\0');
        Check(mz_zip_reader_extract_to_mem(&Zip, Index, Data.data(), Data.size(), 0), "ZipExtract");
        Result.emplace(Stat.m_filename, std::move(Data));
    }
    mz_zip_reader_end(&Zip); return Result;
}
static void Archive(const Fs::path& Path, const std::map<std::string, std::string>& Members) {
    mz_zip_archive Zip{}; Check(mz_zip_writer_init_heap(&Zip, 0, 0), "ZipWrite");
    for (const auto& Pair : Members) Check(mz_zip_writer_add_mem(&Zip, Pair.first.c_str(), Pair.second.data(), Pair.second.size(), 0), "ZipAdd");
    void* Data = nullptr; size_t Size = 0;
    Check(mz_zip_writer_finalize_heap_archive(&Zip, &Data, &Size), "ZipFinish");
    Write(Path, {static_cast<const char*>(Data), Size}); mz_free(Data); mz_zip_writer_end(&Zip);
}
static Json Manifest() {
    return {{"SchemaVersion", 2}, {"Script", "Src/Main.luau"}, {"Capabilities", Json::array()},
        {"Extensions", Json::array()}, {"Assets", {"Data.bin"}}, {"ExtensionDeclarations", Json::array()},
        {"Diagnostics", {{"Mode", "Restricted"}}},
        {"Modules", {{"Root", "Src"}, {"Files", {"Main.luau", "Value.luau", "Unused.luau"}},
            {"Requires", {"Pure"}}, {"Lock", "Modules.lock.json"},
            {"Dependencies", {{{"Alias", "Pure"}, {"Root", "Vendor/Pure"}, {"Files", {"Count.luau"}}, {"Requires", Json::array()}}}}}}};
}
static void Execute(LuiProject* Project) {
    LuiDiagnosticPolicyV1 Policy{sizeof(Policy), 1, LUI_DIAGNOSTICS_RESTRICTED, 0};
    auto* Runtime = Lui_CreateWithPolicy(&Policy); Check(Runtime != nullptr, "Runtime");
    Check(Lui_RegisterAsset(Runtime, "Data.bin") == 1, "AssetRegistration");
    LuiProjectModuleMetricsV1 Metrics{sizeof(Metrics),1};
    Check(!Lui_ProjectGetModuleMetricsV1(Runtime,&Metrics),"MetricsBeforeRun");
    LuiProjectRunOptionsV1 Run{sizeof(Run), 1,LUI_PROJECT_RUN_MODULE_METRICS};
    const bool Success = Lui_RunProject(Runtime, Project, &Run) != 0;
    Check(Lui_ProjectGetModuleMetricsV1(Runtime,&Metrics) && Metrics.LoadedModules==3 && Metrics.ResolveCalls==2,"MatchedModuleMetrics");
    Lui_Destroy(Runtime); Check(Success, "SourceCompiledEquivalence");
}
static void NativeCase(const Fs::path& Root,const Fs::path& Image) {
#ifdef _WIN32
    const std::string Platform="WindowsX64",Other="LinuxX64",Binary="Native/Sample.dll";
#else
    const std::string Platform="LinuxX64",Other="WindowsX64",Binary="Native/Sample.so";
#endif
    const auto Directory=Root/"NativeCase";Write(Directory/Binary,Read(Image));
    Write(Directory/"Src/Main.luau","assert(app:GetService('NativeMath'):Add(2,3)==5)");
    Json Methods=Json::array({{{"Name","Add"},{"Arguments",{"number","number"}},{"Returns","number"}},
        {{"Name","Echo"},{"Arguments",{"string"}},{"Returns","string"}},{{"Name","BeginCompletion"},{"Arguments",Json::array()},{"Returns","boolean"}},
        {{"Name","GetCompletionCount"},{"Arguments",Json::array()},{"Returns","number"}},{{"Name","WasCompletionOnOwner"},{"Arguments",Json::array()},{"Returns","boolean"}}});
    Json Declaration{{"SchemaVersion",2},{"AbiVersion",1},{"Provider","Native"},{"Extension",{{"Name","SampleExtension"},{"Version",1},
        {"RequiredCapabilities",{"NativeExtensions"}},{"Provenance",{{"Kind","LocalVendor"},{"Id","Synthetic-test-build"}}},
        {"Bindings",Json::array({{{"Platform",Platform},{"Path",Binary},{"Sha256",Hash(Read(Image))}}})}}},
        {"Services",Json::array({{{"Name","NativeMath"},{"Methods",Methods},{"Signals",Json::array({{{"Name","Completed"},{"Arguments",{"number"}}}})}}})}};
    Write(Directory/"Native.json",Declaration.dump());
    auto Manifest=Json{{"SchemaVersion",2},{"Script","Src/Main.luau"},{"Capabilities",{"NativeExtensions"}},{"Extensions",{"SampleExtension"}},
        {"ExtensionDeclarations",{"Native.json"}},{"Assets",Json::array()},{"Diagnostics",{{"Mode","Restricted"}}},
        {"Modules",{{"Root","Src"},{"Files",{"Main.luau"}},{"Requires",Json::array()},{"Dependencies",Json::array()}}}};
    Write(Directory/"lui.json",Manifest.dump());Options Profile;Profile.Optimization=2;Profile.Debug=0;std::string Error;
    const auto Package=Directory/"Native.lpac",Signature=Directory/"Native.sig";
    Check(!BuildApplication(Directory/"lui.json",Package,"test.native","1.0.0",Profile,Error),"NativeTargetImplicit");
    Check(!BuildApplication(Directory/"lui.json",Package,"test.native","1.0.0",Profile,Error,Other),"WrongNativeTarget");
    Check(BuildApplication(Directory/"lui.json",Package,"test.native","1.0.0",Profile,Error,Platform),Error);
    Check(BuildApplicationDebug(Directory/"lui.json",Package,Directory/"Native.ldbg",Error),Error);
    Check(VerifyApplicationDebug(Package,Directory/"Native.ldbg",Error),Error);
    Check(SignApplication(Package,Root/"Private.pem",Signature,Error),Error);
    LuiProject* Project=nullptr;char Diagnostic[256]{};
    Check(Lui_ApplicationPrepareV1(Package.u8string().c_str(),Signature.u8string().c_str(),(Root/"Publisher.pem").u8string().c_str(),&Project,Diagnostic,sizeof(Diagnostic)),Diagnostic);
    Fs::remove(Directory/Binary); // Loader must consume authenticated captured bytes.
    LuiDiagnosticPolicyV1 Policy{sizeof(Policy),1,LUI_DIAGNOSTICS_RESTRICTED,0};auto* Runtime=Lui_CreateWithPolicy(&Policy);
    LuiProjectNativeOptionsV1 Native{sizeof(Native),1,0,0};
    Check(!Lui_LoadProjectNative(Runtime,Project,&Native),"NativeImplicitTrust");
    Native.Flags=LUI_PROJECT_NATIVE_TRUSTED;
    Check(!Lui_LoadProjectNative(Runtime,Project,&Native),"NativeMissingGrant");
    LuiCapabilityDeclarationV1 Grants{sizeof(Grants),1,LUI_CAPABILITY_NATIVE_EXTENSIONS};Check(Lui_DeclareCapabilities(Runtime,&Grants),"NativeGrant");
    Check(Lui_LoadProjectNative(Runtime,Project,&Native),Lui_GetLastError(Runtime));
    LuiProjectRunOptionsV1 Run{sizeof(Run),1};Check(Lui_RunProject(Runtime,Project,&Run),Lui_GetLastError(Runtime));
    Lui_Destroy(Runtime);Lui_ProjectRelease(Project);
    auto Changed=Members(Package);Changed.at(Binary)[0]^=1;Archive(Directory/"Corrupt.lpac",Changed);
    ApplicationTrust Trust{ReadPublisherKey(Root/"Publisher.pem"),Read(Signature)};
    Check(!LoadApplication(Directory/"Corrupt.lpac",Trust,Error),"NativeCorruptionAdmitted");
    const auto ForeignBinary=std::string("Native/Foreign")+(Other=="WindowsX64"?".dll":".so");
    Write(Directory/ForeignBinary,Read(Image));Declaration["Extension"]["Bindings"][0]["Platform"]=Other;
    Declaration["Extension"]["Bindings"][0]["Path"]=ForeignBinary;
    Write(Directory/"Native.json",Declaration.dump());
    Check(BuildApplication(Directory/"lui.json",Directory/"Foreign.lpac","test.native","1.0.0",Profile,Error,Other),Error);
    Check(SignApplication(Directory/"Foreign.lpac",Root/"Private.pem",Directory/"Foreign.sig",Error),Error);
    Trust.Signature=Read(Directory/"Foreign.sig");
    Check(!LoadApplication(Directory/"Foreign.lpac",Trust,Error) && Error=="[LUI:Project] IncompatibleNativePlatform","ForeignNativeAdmitted");
}
int main(int Count, char** Arguments) {
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
#endif
    try {
        const auto Root = Count == 2 ? Fs::absolute(Fs::u8path(Arguments[1])) : Fs::temp_directory_path() / ("LuiApplicationPackage-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        Check(!Fs::exists(Root), "FixtureRootExists");
        Fs::create_directory(Root); Keys(Root); Keys(Root/"WrongPublisher");
        Write(Root/"lui.json", Manifest().dump());
        Write(Root/"Src/Main.luau", "local V = require('./Value')\nlocal D=require('@Pure/Count')\nassert(V.Answer == D.Answer)\n");
        Write(Root/"Src/Value.luau", "return {Answer = 42}\n");
        const std::string Dependency="return {Answer = 42}\n";
        Write(Root/"Vendor/Pure/Count.luau", Dependency);
        Write(Root/"Modules.lock.json", Json{{"SchemaVersion",1},{"Packages", {{{"Alias","Pure"},
            {"Provenance",{{"Kind","LocalVendor"},{"Id","SyntheticFixture"}}},
            {"Files", {{{"Path","Count.luau"},{"Sha256",Hash(Dependency)}}}}}}}}.dump());
        Write(Root/"Src/Unused.luau", "error('UNUSED_MODULE_EXECUTED')\nreturn false\n");
        Write(Root/"ServerOnly.luau", "SERVER_ONLY_CANARY"); Write(Root/"Deployment.env", "SECRET_CANARY");
        const std::string Resource("\0\1\2BinaryResource", 17); Write(Root/"Data.bin", Resource);
        Options Profile; Profile.Optimization = 2; Profile.Debug = 0; std::string Error;
        const auto Package = Root/"App.lpac", Signature = Root/"App.lpac.sig";
        Check(BuildApplication(Root/"lui.json", Package, "test.app", "1.0.0", Profile, Error), Error);
        Check(BuildApplication(Root/"lui.json", Root/"Again.lpac", "test.app", "1.0.0", Profile, Error), Error);
        Check(Read(Package) == Read(Root/"Again.lpac"), "DeterministicPackage");
        Check(!BuildApplication(Root/"lui.json", Package, "test.app", "1.0.0", Profile, Error), "OutputOverwrite");
        Check(SignApplication(Package, Root/"Private.pem", Signature, Error), Error);
        Check(SignApplication(Package, Root/"Private.pem", Root/"Again.sig", Error), Error);
        Check(Read(Signature) == Read(Root/"Again.sig"), "DeterministicSignature");
        ApplicationTrust Trust{ReadPublisherKey(Root/"Publisher.pem"), Read(Signature)};
        auto Loaded = LoadApplication(Package, Trust, Error); Check(bool(Loaded), Error);
        Check(BuildApplicationDebug(Root/"lui.json", Package, Root/"App.ldbg", Error), Error);
        Check(BuildApplicationDebug(Root/"lui.json", Package, Root/"Again.ldbg", Error), Error);
        Check(Read(Root/"App.ldbg") == Read(Root/"Again.ldbg"), "DeterministicDebugArtifact");
        Check(VerifyApplicationDebug(Package, Root/"App.ldbg", Error), Error);
        auto DebugMembers=Members(Root/"App.ldbg");
        auto DebugIndex=Json::parse(DebugMembers.at("LuiDebug.json"));
        auto ChangedDebug=DebugMembers;
        ChangedDebug.at(DebugIndex["Modules"][0]["SourceMember"].get<std::string>())+="-- changed source";
        Archive(Root/"ChangedSource.ldbg",ChangedDebug);
        Check(!VerifyApplicationDebug(Package,Root/"ChangedSource.ldbg",Error),"DebugSourceTamper");
        ChangedDebug=DebugMembers;
        ChangedDebug.at(DebugIndex["Modules"][0]["Member"].get<std::string>())[0]^=1;
        Archive(Root/"ChangedCode.ldbg",ChangedDebug);
        Check(!VerifyApplicationDebug(Package,Root/"ChangedCode.ldbg",Error),"DebugCodeTamper");
        ChangedDebug=DebugMembers;ChangedDebug.emplace("Unlisted.txt","debug canary");
        Archive(Root/"ExtraDebug.ldbg",ChangedDebug);
        Check(!VerifyApplicationDebug(Package,Root/"ExtraDebug.ldbg",Error),"DebugUnexpectedMember");
        auto Repacked=Read(Package);Repacked[Repacked.size()-2]=1;Repacked.push_back('X');
        Write(Root/"Repacked.lpac",Repacked);
        Check(bool(LoadApplication(Root/"Repacked.lpac",Trust,Error)),"EquivalentIndexRepack");
        Check(!VerifyApplicationDebug(Root/"Repacked.lpac",Root/"App.ldbg",Error) && Error=="[LUI:Project] DebugBuildMismatch","DebugRawArchiveBinding");
        Check(BuildApplication(Root/"lui.json", Root/"Other.lpac", "test.other", "1.0.0", Profile, Error), Error);
        Check(!VerifyApplicationDebug(Root/"Other.lpac", Root/"App.ldbg", Error) && Error == "[LUI:Project] DebugBuildMismatch", "DebugExactBuild");
        Write(Root/"Mixed.pem", Read(Root/"Publisher.pem") + Read(Root/"Private.pem"));
        bool KeyRejected = false; try { ReadPublisherKey(Root/"Mixed.pem"); } catch (...) { KeyRejected = true; }
        Check(KeyRejected, "ConcatenatedKeyRejected");
        Check(Loaded->GetApplication()->ReadResource("Data.bin") == Resource, "ResourceBytes");
        Check(Loaded->GetSources().GetSources().at("app:Value.luau").Bytes.empty(), "SourceRetained");
        Check(Loaded->GetArtifacts().size() == 4, "ModuleInventory");
        auto Files = Members(Package);
        for (const auto& Pair : Files) Check(Pair.first.find(".luau") == std::string::npos || Pair.first.find(".luauc") != std::string::npos, "SourceDistributed");
        Check(!Files.count("ServerOnly.luau") && !Files.count("Deployment.env") && !Files.count("Private.pem"), "ContentSeparation");
        Check(!LoadApplication(Package, {}, Error) && Error == "[LUI:Project] PublisherTrustRequired", "UnsignedAdmission");
        auto Wrong = Trust; Wrong.PublicKey = ReadPublisherKey(Root/"WrongPublisher/Publisher.pem");
        Check(!LoadApplication(Package, Wrong, Error) && Error == "[LUI:Project] SignatureMismatch", "WrongPublisher");
        Wrong = Trust; Wrong.Version = "2.0.0";
        Check(!LoadApplication(Package, Wrong, Error) && Error == "[LUI:Project] ApplicationPolicyMismatch", "VersionPolicy");
        Wrong = Trust; Wrong.Signature[0] ^= 1;
        Check(!LoadApplication(Package, Wrong, Error), "SignatureCorruption");
        auto Changed = Files; Changed.at("Data.bin")[3] ^= 1; Archive(Root/"Corrupt.lpac", Changed);
        Check(!LoadApplication(Root/"Corrupt.lpac", Trust, Error) && Error == "[LUI:Project] IntegrityMismatch", "ResourceCorruption");
        Changed = Files; auto Index = Json::parse(Changed.at("LuiApplication.json")); Index["LuauRevision"] = std::string(40, '0');
        Changed.at("LuiApplication.json") = Index.dump(); Archive(Root/"WrongVersion.lpac", Changed);
        Check(!LoadApplication(Root/"WrongVersion.lpac", Trust, Error) && Error == "[LUI:Project] IncompatibleBytecode", "BytecodePin");
        Changed = Files; Index = Json::parse(Changed.at("LuiApplication.json")); Index["RuntimeContract"] = "UnknownRuntime";
        Changed.at("LuiApplication.json") = Index.dump(); Archive(Root/"WrongRuntime.lpac", Changed);
        Check(!LoadApplication(Root/"WrongRuntime.lpac", Trust, Error) && Error == "[LUI:Project] IncompatibleApplication", "RuntimeContract");
        Changed = Files; Index = Json::parse(Changed.at("LuiApplication.json")); Index["ApplicationVersion"] = "2.0.0";
        Changed.at("LuiApplication.json") = Index.dump(); Archive(Root/"TamperedIndex.lpac", Changed);
        Check(!LoadApplication(Root/"TamperedIndex.lpac", Trust, Error) && Error == "[LUI:Project] SignatureMismatch", "SignatureCoverage");
        Check(!SignApplication(Root/"Corrupt.lpac", Root/"Private.pem", Root/"Invalid.sig", Error), "CorruptSigning");
        Changed = Files; Changed.emplace("../Outside", "bad"); Archive(Root/"BadPath.lpac", Changed);
        Check(!LoadApplication(Root/"BadPath.lpac", Trust, Error), "Traversal");
        Changed = Files; Changed.erase(Changed.begin()); Archive(Root/"Missing.lpac", Changed);
        Check(!LoadApplication(Root/"Missing.lpac", Trust, Error), "MissingMember");
        Changed = Files;
        const auto DependencyIndex = Json::parse(Changed.at("LuiApplication.json"));
        for (const auto& Module : DependencyIndex.at("Modules"))
            if (Module.at("Id") == "dep:Pure/Count.luau") Changed.erase(Module.at("Member").get<std::string>());
        Archive(Root/"MissingDependency.lpac", Changed);
        Check(!LoadApplication(Root/"MissingDependency.lpac", Trust, Error) && Error == "[LUI:Project] MissingFile", "MissingDependency");
        Write(Root/"Truncated.lpac", Read(Package).substr(0, 100));
        Check(!LoadApplication(Root/"Truncated.lpac", Trust, Error), "TruncatedArchive");
        Changed = Files; Changed.emplace("data.bin", "case collision"); Archive(Root/"Duplicate.lpac", Changed);
        Check(!LoadApplication(Root/"Duplicate.lpac", Trust, Error), "CaseCollision");
        Changed = Files;
        const auto ModuleName = Json::parse(Changed.at("LuiApplication.json")).at("Modules").at(0).at("Member").get<std::string>();
        Changed.at(ModuleName)[0] = 0; Archive(Root/"CorruptCode.lpac", Changed);
        Check(!LoadApplication(Root/"CorruptCode.lpac", Trust, Error) && Error == "[LUI:Project] IntegrityMismatch", "CodeCorruption");
        Changed = Files; Changed.at("LuiApplication.json") = "{\"Format\":\"LUI-LPAC\"," + Changed.at("LuiApplication.json").substr(1);
        Archive(Root/"DuplicateJson.lpac", Changed);
        Check(!LoadApplication(Root/"DuplicateJson.lpac", Trust, Error) && Error == "[LUI:Project] InvalidJson", "DuplicateJsonKey");
        Changed = Files; Changed.at("LuiApplication.json") = std::string(1024 * 1024 + 1, ' ');
        Archive(Root/"LargeIndex.lpac", Changed);
        Check(!LoadApplication(Root/"LargeIndex.lpac", Trust, Error) && Error == "[LUI:Project] LimitExceeded", "IndexBound");
        Changed = Files; for (unsigned Item=0; Item<1537; ++Item) Changed.emplace("Extra/"+std::to_string(Item), "");
        Archive(Root/"TooMany.lpac", Changed);
        Check(!LoadApplication(Root/"TooMany.lpac", Trust, Error) && Error == "[LUI:Project] LimitExceeded", "EntryBound");
        LuiProject* Compiled = nullptr; char Diagnostic[256]{};
        Check(Lui_ApplicationPrepareV1(Package.u8string().c_str(), Signature.u8string().c_str(),
            (Root/"Publisher.pem").u8string().c_str(), &Compiled, Diagnostic, sizeof(Diagnostic)) == 1, Diagnostic);
        Execute(Compiled);
        uint64_t Required = 0; Check(Lui_ProjectCopyResourceV1(Compiled, "Data.bin", nullptr, 0, &Required) && Required == Resource.size(), "ResourceQuery");
        std::string Copy(Required, '\0'); Check(Lui_ProjectCopyResourceV1(Compiled, "Data.bin", Copy.data(), Copy.size(), &Required) && Copy == Resource, "ResourceCopy");
        Lui_ProjectRelease(Compiled);
        LuiProject* Source = nullptr; LuiProjectOptionsV1 Prepare{sizeof(Prepare), 1}; const auto Path = (Root/"lui.json").u8string();
        Check(Lui_ProjectPrepare(&Prepare, Path.data(), Path.size(), &Source, Diagnostic, sizeof(Diagnostic)) == 1, Diagnostic);
        Execute(Source); Lui_ProjectRelease(Source);
        auto Privileged = Manifest(); Privileged["Capabilities"] = {"network.server"};
        Write(Root/"lui.json", Privileged.dump());
        Check(BuildApplication(Root/"lui.json", Root/"Denied.lpac", "test.denied", "1.0.0", Profile, Error), Error);
        Check(SignApplication(Root/"Denied.lpac", Root/"Private.pem", Root/"Denied.sig", Error), Error);
        Check(Lui_ApplicationPrepareV1((Root/"Denied.lpac").u8string().c_str(), (Root/"Denied.sig").u8string().c_str(),
            (Root/"Publisher.pem").u8string().c_str(), &Compiled, Diagnostic, sizeof(Diagnostic)) == 1, Diagnostic);
        LuiDiagnosticPolicyV1 Policy{sizeof(Policy), 1, LUI_DIAGNOSTICS_RESTRICTED, 0};
        auto* Runtime = Lui_CreateWithPolicy(&Policy); Check(Runtime != nullptr, "DeniedRuntime");
        LuiCapabilityDeclarationV1 Grant{sizeof(Grant), 1, 0}; Check(Lui_DeclareCapabilities(Runtime, &Grant) == 1, "HostGrant");
        LuiProjectRunOptionsV1 Run{sizeof(Run), 1};
        Check(Lui_RunProject(Runtime, Compiled, &Run) == 0 && std::string(Lui_GetLastError(Runtime)) == "[LUI:Modules] CapabilityDenied", "SignedMetadataGrantedCapability");
        Lui_Destroy(Runtime); Lui_ProjectRelease(Compiled); Write(Root/"lui.json", Manifest().dump());
        const auto MainSource = Read(Root/"Src/Main.luau");
        Write(Root/"Src/Main.luau", "error('PRIVATE_SIGNED_PACKAGE_CANARY')");
        Check(BuildApplication(Root/"lui.json", Root/"Diagnostic.lpac", "test.diagnostic", "1.0.0", Profile, Error), Error);
        Check(SignApplication(Root/"Diagnostic.lpac", Root/"Private.pem", Root/"Diagnostic.sig", Error), Error);
        Check(Lui_ApplicationPrepareV1((Root/"Diagnostic.lpac").u8string().c_str(), (Root/"Diagnostic.sig").u8string().c_str(),
            (Root/"Publisher.pem").u8string().c_str(), &Compiled, Diagnostic, sizeof(Diagnostic)) == 1, Diagnostic);
        Runtime = Lui_CreateWithPolicy(&Policy); Check(Runtime != nullptr, "DiagnosticRuntime");
        Check(Lui_RegisterAsset(Runtime,"Data.bin") == 1, "DiagnosticAsset");
        Check(Lui_RunProject(Runtime,Compiled,&Run) == 0, "CompiledError");
        const std::string Message = Lui_GetLastError(Runtime);
        Check(Message.size() < 128 && Message.find("PRIVATE_SIGNED_PACKAGE_CANARY") == std::string::npos, "DiagnosticRedaction");
        Lui_Destroy(Runtime); Lui_ProjectRelease(Compiled); Write(Root/"Src/Main.luau", MainSource);
        Write(Root/"Src/Value.luau", "error('LOOSE_SOURCE_OVERRIDE')");
        Check(bool(LoadApplication(Package, Trust, Error)), "SourceOverride");
        Write(Root/"Src/Value.luau", "return {Answer = 42}\n");
        if(Count==3 && std::string(Arguments[1])=="--native") NativeCase(Root,Fs::u8path(Arguments[2]));
        std::printf("[LUI:PackagingTest] Passed ArchiveBytes=%zu BytecodeBytes=%zu RetainedBytes=%zu\n", Read(Package).size(),
            Loaded->GetBytecodeBytes(), Loaded->GetRetainedBytes());
        return 0;
    } catch (const std::exception& Error) { std::fprintf(stderr, "[LUI:PackagingTest] %s\n", Error.what()); return 1; }
}
