#include "Package.h"
#include "Application.h"
#include "Files.h"
#include <nlohmann/json.hpp>
#include <cstdio>
#include <iostream>
#include <fstream>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#endif
int main(int Count, char** Arguments) {
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
#endif
    try {
        std::vector<std::string> Args;
#ifdef _WIN32
        int WideCount=0; wchar_t** Wide=CommandLineToArgvW(GetCommandLineW(),&WideCount);
        if (!Wide) throw std::runtime_error("InvalidInput");
        for (int Index=0;Index<WideCount;++Index) {
            const int Bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,Wide[Index],-1,nullptr,0,nullptr,nullptr);
            if (!Bytes) {LocalFree(Wide); throw std::runtime_error("InvalidInput");}
            std::string Value(Bytes,'\0');
            WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,Wide[Index],-1,Value.data(),Bytes,nullptr,nullptr);
            Value.pop_back(); Args.push_back(std::move(Value));
        }
        LocalFree(Wide);
#else
        for (int Index=0;Index<Count;++Index) Args.emplace_back(Arguments[Index]);
#endif
        using namespace Lui::Project;
        std::shared_ptr<const PackageSnapshot> Package; std::string Error;
        for (const auto& Arg:Args) if (Arg.size()>4096 || !Internal::Utf8(Arg)) throw std::runtime_error("InvalidInput");
        if (Args.size() >= 3 && (Args[1] == "--compile" || Args[1] == "--inspect-application" ||
            Args[1] == "--verify-application" || Args[1] == "--sign-application" || Args[1] == "--debug" || Args[1] == "--verify-debug")) {
            const auto Input = std::filesystem::u8path(Args[2]);
            auto InspectedPath = Input;
            if (Args[1] == "--compile" && (Args.size() == 6 || Args.size() == 7)) {
                Options Profile; Profile.Optimization = 2; Profile.Debug = 0;
                if (!BuildApplication(Input, std::filesystem::u8path(Args[3]), Args[4], Args[5], Profile, Error, Args.size() == 7 ? Args[6] : "")) {
                    std::cerr << Error << '\n'; return 1;
                }
                InspectedPath = std::filesystem::u8path(Args[3]);
            } else if (Args[1] == "--debug" && Args.size() == 5) {
                InspectedPath = std::filesystem::u8path(Args[3]);
                if (!BuildApplicationDebug(Input, InspectedPath, std::filesystem::u8path(Args[4]), Error)) { std::cerr << Error << '\n'; return 1; }
            } else if (Args[1] == "--verify-debug" && Args.size() == 4) {
                if (!VerifyApplicationDebug(Input, std::filesystem::u8path(Args[3]), Error)) { std::cerr << Error << '\n'; return 1; }
            } else if (Args[1] == "--sign-application" && Args.size() == 5) {
                if (!SignApplication(Input, std::filesystem::u8path(Args[3]), std::filesystem::u8path(Args[4]), Error)) {
                    std::cerr << Error << '\n'; return 1;
                }
            } else if (Args[1] == "--verify-application" && Args.size() == 5) {
                const auto Signature = std::filesystem::absolute(std::filesystem::u8path(Args[3]));
                ApplicationTrust Trust;
                Trust.Signature = Internal::Anchor(Signature.parent_path()).Read(Signature.filename().u8string(), 64).Bytes;
                Trust.PublicKey = ReadPublisherKey(std::filesystem::u8path(Args[4]));
                if (!LoadApplication(Input, Trust, Error)) { std::cerr << Error << '\n'; return 1; }
            } else if (!(Args[1] == "--inspect-application" && Args.size() == 3)) throw std::runtime_error("InvalidInput");
            const auto Inspected = InspectApplication(InspectedPath, Error);
            if (Inspected.empty()) { std::cerr << Error << '\n'; return 1; }
            const auto Index = nlohmann::json::parse(Inspected);
            auto SourceDescriptor = Index.at("Descriptor");
            SourceDescriptor["PreparationVersion"] = 1; SourceDescriptor["CompileProfile"] = "SourcesOnly"; SourceDescriptor.erase("ArtifactHashes");
            size_t Assets = 0; for (const auto& File : Index.at("Files")) if (File.at("Role") == "Resource") ++Assets;
            std::cout << nlohmann::json{{"SchemaVersion", 1}, {"Profile", "CompiledApplicationV1"}, {"PackageDigest", Hash(Inspected)},
                {"ApplicationIdentity", Index.at("Identity")}, {"ApplicationVersion", Index.at("ApplicationVersion")},
                {"RuntimeContract", Index.at("RuntimeContract")}, {"LuauRevision", Index.at("LuauRevision")},
                {"Verification", Args[1] == "--verify-application" ? "Verified" : Args[1] == "--sign-application" ? "Signed" : Args[1] == "--compile" ? "LocalBuild" : Args[1] == "--verify-debug" ? "DebugMatched" : Args[1] == "--debug" ? "DebugBuilt" : "Unverified"},
                {"SourceDigest", Hash(SourceDescriptor.dump())}, {"CompiledDigest", Hash(Index.at("Descriptor").dump())},
                {"SourceCount", Index.at("Modules").size()}, {"AssetCount", Assets}}.dump() << '\n';
            return 0;
        }
        if(Args.size()==4 && Args[1]=="--types") {
            const auto Sources=Prepare(std::filesystem::u8path(Args[2]),{},Error);
            if(!Sources) {std::cerr<<Error<<'\n';return 1;}
            std::ifstream Input(std::filesystem::u8path(Args[3]),std::ios::binary);
            if(!Input) throw std::runtime_error("InvalidInput");
            Input.seekg(0,std::ios::end);const auto Size=Input.tellg();
            if(Size<=0 || Size>8*1024*1024) throw std::runtime_error("InvalidInput");
            Input.seekg(0);std::string Definitions(static_cast<size_t>(Size),'\0');
            if(!Input.read(Definitions.data(),Definitions.size())) throw std::runtime_error("InvalidInput");
            // Reuse the exact project-checker merger; never duplicate declared type generation.
            std::cout<<MergeDefinitions(Sources->GetDeclarations(),Definitions);return 0;
        }
        if (Args.size()==4 && Args[1]=="--stage") {
            Package=CapturePackage(std::filesystem::u8path(Args[2]),{},Error);
            if (Package && !StagePackage(*Package,std::filesystem::u8path(Args[3]),{},Error)) Package.reset();
        } else if (Args.size()==3 && Args[1]=="--verify") Package=VerifyPackage(std::filesystem::u8path(Args[2]),{},Error);
        else throw std::runtime_error("InvalidInput");
        if (!Package) {std::cerr<<Error<<'\n'; return 1;}
        const auto Index=nlohmann::json::parse(Package->GetIndex());
        std::cout<<nlohmann::json{{"SchemaVersion",Index.at("SchemaVersion")},{"Profile",Index.at("Profile")},{"PackageDigest",Package->GetDigest()},
            {"SourceDigest",Package->GetPrepared().GetSources().GetDigest()},{"CompiledDigest",Package->GetPrepared().GetDigest()},
            {"SourceCount",Index.at("Sources").size()},{"AssetCount",Index.at("Assets").size()}}.dump()<<'\n';
        return 0;
    } catch (const std::bad_alloc&) {std::fputs("[LUI:Project] LimitExceeded\n",stderr);}
    catch (...) {std::fputs("[LUI:Project] InvalidInput\n",stderr);}
    return 1;
}
