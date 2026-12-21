#include "Application.h"
#include "Package.h"
#include "Files.h"
#include "Json.h"
#include "Luau/Bytecode.h"
#include <miniz.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <algorithm>
#include <cstdlib>
#include <limits>
#include <set>

namespace Lui::Project {
using Json = nlohmann::json;
using namespace Internal;
namespace {
constexpr size_t MaximumArchive = 96 * 1024 * 1024, MaximumIndex = 1024 * 1024;
constexpr const char* IndexName = "LuiApplication.json";
constexpr const char* Domain = "LUI-LPAC-V1\n";
struct Zip {
    mz_zip_archive Value{};
    bool Writer = false;
    size_t Allocated = 0;
    // Bound untrusted central-directory allocations before miniz parses them.
    // The writer is trusted build tooling and needs room for its output buffer.
    struct alignas(std::max_align_t) Block { size_t Bytes; };
    Zip() {
        Value.m_pAlloc = [](void* Opaque, size_t Count, size_t Size) -> void* {
            auto& Self = *static_cast<Zip*>(Opaque);
            const size_t Limit = Self.Writer ? MaximumArchive * 3 : 8 * 1024 * 1024;
            if ((Size && Count > std::numeric_limits<size_t>::max() / Size) || Count * Size > Limit - Self.Allocated) return nullptr;
            const auto Bytes = Count * Size;
            auto* Data = static_cast<Block*>(std::malloc(sizeof(Block) + Bytes));
            if (!Data) return nullptr;
            Data->Bytes = Bytes; Self.Allocated += Bytes; return Data + 1;
        };
        Value.m_pFree = [](void* Opaque, void* Data) {
            if (!Data) return;
            auto* Header = static_cast<Block*>(Data) - 1;
            static_cast<Zip*>(Opaque)->Allocated -= Header->Bytes; std::free(Header);
        };
        Value.m_pRealloc = [](void* Opaque, void* Data, size_t Size, size_t Count) -> void* {
            auto& Self = *static_cast<Zip*>(Opaque);
            if (Size && Count > std::numeric_limits<size_t>::max() / Size) return nullptr;
            const auto Bytes = Size * Count;
            if (!Data) return Self.Value.m_pAlloc(Opaque, 1, Bytes);
            auto* Header = static_cast<Block*>(Data) - 1; const auto Previous = Header->Bytes;
            const size_t Limit = Self.Writer ? MaximumArchive * 3 : 8 * 1024 * 1024;
            if (Bytes > Limit - (Self.Allocated - Previous)) return nullptr;
            auto* Next = static_cast<Block*>(std::realloc(Header, sizeof(Block) + Bytes));
            if (!Next) return nullptr;
            Next->Bytes = Bytes; Self.Allocated = Self.Allocated - Previous + Bytes; return Next + 1;
        };
        Value.m_pAlloc_opaque = this;
    }
    ~Zip() { if (Writer) mz_zip_writer_end(&Value); else mz_zip_reader_end(&Value); }
};
using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using Context = std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>;
void Require(bool Value, const char* Code = "InvalidApplication") { if (!Value) Fail(Code); }
std::string ReadFile(const std::filesystem::path& Path, size_t Maximum) {
    const auto Absolute = std::filesystem::absolute(Path);
    return Anchor(Absolute.parent_path()).Read(Absolute.filename().u8string(), Maximum).Bytes;
}
void WriteFile(const std::filesystem::path& Path, std::string_view Bytes) {
    const auto Absolute = std::filesystem::absolute(Path);
    Anchor(Absolute.parent_path()).Write(Absolute.filename().u8string(), Bytes);
}
Key ReadKey(const std::filesystem::path& Path, bool Private) {
    auto Bytes = ReadFile(Path, 16384);
    const auto Start = Bytes.find_first_not_of(" \t\r\n");
    const std::string Header = Private ? "-----BEGIN PRIVATE KEY-----" : "-----BEGIN PUBLIC KEY-----";
    Require(Start != std::string::npos && Bytes.compare(Start, Header.size(), Header) == 0, "InvalidPublisherKey");
    std::unique_ptr<BIO, decltype(&BIO_free)> Input(BIO_new_mem_buf(Bytes.data(), int(Bytes.size())), BIO_free);
    Require(bool(Input), "InvalidPublisherKey");
    auto NoPassword = [](char*, int, int, void*) { return 0; };
    Key Result(Private ? PEM_read_bio_PrivateKey(Input.get(), nullptr, NoPassword, nullptr) :
        PEM_read_bio_PUBKEY(Input.get(), nullptr, NoPassword, nullptr), EVP_PKEY_free);
    Require(Result && EVP_PKEY_is_a(Result.get(), "ED25519"), "InvalidPublisherKey");
    const char* Remaining = nullptr;
    const auto Count = BIO_get_mem_data(Input.get(), &Remaining);
    Require(Count >= 0 && (Count == 0 || std::all_of(Remaining, Remaining + Count, [](unsigned char Byte) {
        return Byte == ' ' || Byte == '\t' || Byte == '\r' || Byte == '\n';
    })), "InvalidPublisherKey");
    return Result;
}
template<class Function> auto Guard(std::string& Error, Function Work) -> decltype(Work()) {
    Error.clear();
    try { return Work(); }
    catch (const Failure& Reason) { Error = std::string("[LUI:Project] ") + Reason.what(); }
    catch (const std::bad_alloc&) { Error = "[LUI:Project] LimitExceeded"; }
    catch (...) { Error = "[LUI:Project] InvalidApplication"; }
    return {};
}
void Shape(const Json& Object, std::initializer_list<const char*> Fields) {
    Require(Object.is_object() && Object.size() == Fields.size());
    for (const auto* Field : Fields) Require(Object.contains(Field));
}
std::string Text(const Json& Value, size_t Maximum = 512) {
    Require(Value.is_string()); auto Result = Value.get<std::string>();
    Require(!Result.empty() && Result.size() <= Maximum && Utf8(Result)); return Result;
}
size_t Size(const Json& Value, size_t Maximum) {
    Require(Value.is_number_unsigned() && Value.get<uint64_t>() <= Maximum, "LimitExceeded");
    return Value.get<size_t>();
}
void Identity(const std::string& Name, const std::string& Version) {
    Require(Name.size() <= 64 && Name.find('/') == std::string::npos && PathValid(Name), "InvalidApplicationIdentity");
    Require(!Version.empty() && Version.size() <= 32 && std::count(Version.begin(), Version.end(), '.') == 2 &&
        Version.front() != '.' && Version.back() != '.' && Version.find("..") == std::string::npos &&
        std::all_of(Version.begin(), Version.end(), [](char C) { return (C >= '0' && C <= '9') || C == '.'; }), "InvalidApplicationVersion");
}
void Charge(size_t& Total, size_t Count, size_t Maximum) {
    Require(Total <= Maximum && Count <= Maximum - Total, "LimitExceeded"); Total += Count;
}
void WriteArchive(const std::map<std::string, std::string>& Members, const std::filesystem::path& Output) {
    Zip Archive; Archive.Writer = true;
    Require(mz_zip_writer_init_heap(&Archive.Value, 0, 0));
    PathIndex Paths; size_t Total = 0;
    for (const auto& Pair : Members) {
        Paths.Add(Pair.first); Charge(Total, Pair.second.size() + Pair.first.size() * 2 + 256, MaximumArchive);
        Require(mz_zip_writer_add_mem(&Archive.Value, Pair.first.c_str(), Pair.second.data(), Pair.second.size(), MZ_NO_COMPRESSION));
    }
    void* Data = nullptr; size_t Bytes = 0;
    Require(mz_zip_writer_finalize_heap_archive(&Archive.Value, &Data, &Bytes));
    auto Free = [&](void* Pointer) { Archive.Value.m_pFree(&Archive, Pointer); };
    std::unique_ptr<void, decltype(Free)> Buffer(Data, Free);
    Require(Bytes <= MaximumArchive, "LimitExceeded");
    WriteFile(Output, std::string_view(static_cast<const char*>(Data), Bytes));
}
}

std::string ApplicationArchive::Read(const std::string& Name, size_t Maximum) const {
    auto Found = Entries.find(Name); Require(Found != Entries.end(), "MissingFile");
    Zip Archive;
    Require(mz_zip_reader_init_mem(&Archive.Value, Bytes.data(), Bytes.size(), 0));
    mz_zip_archive_file_stat Stat{};
    Require(mz_zip_reader_file_stat(&Archive.Value, Found->second, &Stat));
    Require(Stat.m_uncomp_size <= Maximum, "LimitExceeded");
    std::string Result(size_t(Stat.m_uncomp_size), '\0');
    Require(mz_zip_reader_extract_to_mem(&Archive.Value, Found->second, Result.data(), Result.size(), 0), "IntegrityMismatch");
    return Result;
}
std::string ApplicationArchive::ReadResource(const std::string& Name) const {
    Require(Resources.count(Name) != 0, "MissingResource");
    return Read(Name, 16 * 1024 * 1024);
}
struct ApplicationCapture {
    static std::shared_ptr<ApplicationArchive> OpenContainer(const std::filesystem::path& Path, const char* Name) {
        auto Result = std::make_shared<ApplicationArchive>();
        Result->Bytes = ReadFile(Path, MaximumArchive);
        Require(Result->Bytes.size() >= 22);
        Zip Archive;
        Require(mz_zip_reader_init_mem(&Archive.Value, Result->Bytes.data(), Result->Bytes.size(), 0));
        const auto Count = mz_zip_reader_get_num_files(&Archive.Value);
        Require(Count >= 2 && Count <= 1536, "LimitExceeded");
        PathIndex Paths;
        for (unsigned Index = 0; Index < Count; ++Index) {
            mz_zip_archive_file_stat Stat{};
            Require(mz_zip_reader_file_stat(&Archive.Value, Index, &Stat));
            Require(Stat.m_method == 0 && !Stat.m_is_directory && !Stat.m_is_encrypted && Stat.m_is_supported &&
                Stat.m_comp_size == Stat.m_uncomp_size && Stat.m_uncomp_size <= 16 * 1024 * 1024 &&
                Stat.m_comment_size == 0 && (Stat.m_bit_flag & ~(2048u | 8u)) == 0 &&
                (((Stat.m_external_attr >> 16) & 0170000) == 0 || ((Stat.m_external_attr >> 16) & 0170000) == 0100000));
            const auto Length = mz_zip_reader_get_filename(&Archive.Value, Index, nullptr, 0);
            Require(Length > 1 && Length <= 513);
            std::string Name(Length, '\0');
            Require(mz_zip_reader_get_filename(&Archive.Value, Index, Name.data(), Length) == Length);
            Name.pop_back(); Paths.Add(Name);
            Result->Entries.emplace(Name, Index);
        }
        Require(mz_zip_validate_archive(&Archive.Value, MZ_ZIP_FLAG_VALIDATE_HEADERS_ONLY));
        Result->Index = Result->Read(Name, MaximumIndex);
        return Result;
    }
    static std::shared_ptr<ApplicationArchive> Open(const std::filesystem::path& Path) {
        auto Result = OpenContainer(Path, IndexName);
        auto Index = ParseJson(Result->Index);
        Require(Index.dump() == Result->Index);
        auto Base = Index;
        if (Index.at("Version") == 2) {
            Require(Index.contains("NativeTarget") && (Index.at("NativeTarget") == "WindowsX64" || Index.at("NativeTarget") == "LinuxX64"));
            Base.erase("NativeTarget");
        }
        Shape(Base, {"Format", "Version", "Identity", "ApplicationVersion", "RuntimeContract", "LuauRevision",
            "BytecodeVersion", "Descriptor", "Modules", "Files"});
        Require(Index.at("Format") == "LUI-LPAC" && Index.at("Version").is_number_unsigned() && (Index.at("Version") == 1 || Index.at("Version") == 2) &&
            Index.at("RuntimeContract") == "LuiProjectV1", "IncompatibleApplication");
        Require(Index.at("LuauRevision") == LUI_PROJECT_LUAU_REVISION && Index.at("BytecodeVersion").is_number_unsigned() &&
            Index.at("BytecodeVersion") == LBC_VERSION_TARGET, "IncompatibleBytecode");
        Identity(Text(Index.at("Identity"), 64), Text(Index.at("ApplicationVersion"), 32));
        Require(Index.at("Modules").is_array() && !Index.at("Modules").empty() && Index.at("Modules").size() <= 256 &&
            Index.at("Files").is_array() && Index.at("Files").size() <= 1279, "LimitExceeded");
        return Result;
    }
    static void Verify(const ApplicationArchive& Archive, const ApplicationTrust& Trust) {
        Require(Trust.PublicKey.size() == 32 && Trust.Signature.size() == 64, "PublisherTrustRequired");
        Key Publisher(EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr,
            reinterpret_cast<const unsigned char*>(Trust.PublicKey.data()), Trust.PublicKey.size()), EVP_PKEY_free);
        Context Verify(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        const auto Message = std::string(Domain) + Archive.Index;
        Require(Publisher && Verify && EVP_DigestVerifyInit(Verify.get(), nullptr, nullptr, nullptr, Publisher.get()) == 1 &&
            EVP_DigestVerify(Verify.get(), reinterpret_cast<const unsigned char*>(Trust.Signature.data()), Trust.Signature.size(),
                reinterpret_cast<const unsigned char*>(Message.data()), Message.size()) == 1, "SignatureMismatch");
        const auto Index = ParseJson(Archive.Index);
        Require((Trust.Identity.empty() || Index.at("Identity") == Trust.Identity) &&
            (Trust.Version.empty() || Index.at("ApplicationVersion") == Trust.Version), "ApplicationPolicyMismatch");
    }
    static std::shared_ptr<const CompiledSnapshot> Load(std::shared_ptr<ApplicationArchive> Archive, std::string& Error, bool Admit = true) {
        auto Index = ParseJson(Archive->Index);
        const bool Native = Index.at("Version") == 2;
        if (Native && Admit) {
#ifdef _WIN32
            Require(Index.at("NativeTarget") == "WindowsX64", "IncompatibleNativePlatform");
#else
            Require(Index.at("NativeTarget") == "LinuxX64", "IncompatibleNativePlatform");
#endif
        }
        struct Reader final : SourceReader {
            const ApplicationArchive& Archive;
            std::map<std::string, std::string> Hashes;
            mutable std::set<std::string> Used;
            explicit Reader(const ApplicationArchive& Value) : Archive(Value) {}
            FileData Read(const std::string& Path, size_t Maximum, const std::function<bool()>& = {}) const override {
                Validate(Path);
                return {Hashes.count(Path) ? std::string() : Archive.Read(Path, Maximum), "Package:" + Path};
            }
            void Validate(const std::string& Path) const override {
                Require(PathValid(Path), "InvalidPath");
                Require(Hashes.count(Path) || Archive.Entries.count(Path), "MissingFile"); Used.insert(Path);
            }
            std::string GetSourceHash(const std::string& Path, std::string_view) const override { return Hashes.at(Path); }
        } Input(*Archive);
        auto Result = std::make_shared<CompiledSnapshot>();
        std::set<std::string> Members{IndexName}, ModuleMembers;
        PathIndex LogicalPaths;
        size_t Retained = Archive->Bytes.capacity() + Archive->Index.capacity() + 65536 + Archive->Entries.size() * 2048;
        const auto Limit = Limits{}.RetainedBytes;
        for (const auto& Module : Index.at("Modules")) {
            Shape(Module, {"Id", "Path", "SourceSha256", "Member", "Sha256", "Bytes"});
            const auto Id = Text(Module.at("Id"), 640), Path = Text(Module.at("Path")), Member = Text(Module.at("Member"));
            LogicalPaths.Add(Path);
            Require(Member == "Modules/" + Hash(Id) + ".luauc" && Members.insert(Member).second);
            ModuleMembers.insert(Member);
            Require(Input.Hashes.emplace(Path, Text(Module.at("SourceSha256"), 64)).second);
            auto Bytes = Archive->Read(Member, Limits{}.ArtifactBytes);
            Require(Bytes.size() == Size(Module.at("Bytes"), Limits{}.ArtifactBytes) && Hash(Bytes) == Module.at("Sha256"), "IntegrityMismatch");
            Require(!Bytes.empty() && static_cast<unsigned char>(Bytes.front()) == LBC_VERSION_TARGET, "IncompatibleBytecode");
            Charge(Result->BytecodeBytes, Bytes.size(), Limits{}.BytecodeBytes);
            Charge(Retained, Bytes.capacity() + 8192, Limit);
            Require(Result->Artifacts.emplace(Id, Artifact{std::move(Bytes), Text(Module.at("Sha256"), 64)}).second);
        }
        size_t TotalFiles = 0;
        for (const auto& File : Index.at("Files")) {
            Shape(File, {"Path", "Role", "Sha256", "Bytes"});
            const auto Path = Text(File.at("Path")), Role = Text(File.at("Role"), 16);
            LogicalPaths.Add(Path);
            Require(Members.insert(Path).second && (Role == "Metadata" || Role == "Resource" || (Native && Role == "Native")));
            auto Bytes = Archive->Read(Path, Role == "Metadata" ? MaximumIndex : 16 * 1024 * 1024);
            Require(Bytes.size() == Size(File.at("Bytes"), 16 * 1024 * 1024) && Hash(Bytes) == File.at("Sha256"), "IntegrityMismatch");
            Charge(TotalFiles, Bytes.size(), 64 * 1024 * 1024);
            if (Role == "Resource") Archive->Resources.emplace(Path, Archive->Entries.at(Path));
        }
        Require(Members.size() == Archive->Entries.size(), "UnexpectedFile");
        Result->Sources = Internal::PrepareSources(Input, "lui.json", {}, Error);
        if (!Result->Sources) return {};
        if (!Native) Require(Result->Sources->GetNativeBinaries().empty() && Result->Sources->GetDeclarations().NativeProviders.empty(), "NativePackagesUnsupported");
        else {
            Require(!Result->Sources->GetNativeBinaries().empty(), "InvalidNativePackage");
            for (const auto& Pair : Result->Sources->GetNativeBinaries()) {
                Require(Pair.second.Platform == Index.at("NativeTarget"), "IncompatibleNativePlatform");
                const auto& Files = Index.at("Files");
                Require(std::any_of(Files.begin(), Files.end(), [&](const Json& File) { return File.at("Path") == Pair.first && File.at("Role") == "Native"; }), "InvalidNativePackage");
                Charge(Retained, Pair.second.Bytes.capacity() + 4096, Limit);
            }
        }
        auto Descriptor = ParseJson(Result->Sources->GetDescriptor());
        const auto& Expected = Index.at("Descriptor");
        const auto& Profile = Expected.at("CompileProfile");
        Require(Profile == Json{{"Name", "LuauBytecode"}, {"Optimization", 2}, {"Debug", 0}, {"TypeInfo", 0},
            {"Coverage", 0}, {"Imports", "LiteralBuiltinV1"}}, "IncompatibleBytecode");
        Descriptor["PreparationVersion"] = 2; Descriptor["CompileProfile"] = Profile;
        Json Hashes = Json::object();
        for (const auto& Pair : Result->Artifacts) {
            const auto* Source = Result->Sources->GetSource(Pair.first);
            Require(Source && Input.Hashes.count(Source->StagedPath), "MissingModule");
            Hashes[Pair.first] = Pair.second.Hash;
        }
        Require(Result->Artifacts.size() == Result->Sources->GetSources().size(), "MissingModule");
        for (const auto& Name : Descriptor.at("Manifest").at("Assets")) Require(Archive->Resources.count(Name.get<std::string>()) != 0, "MissingResource");
        Require(Archive->Resources.size() == Descriptor.at("Manifest").at("Assets").size());
        for (const auto& Path : Members) Require(Path == IndexName || ModuleMembers.count(Path) || Input.Used.count(Path), "UnexpectedFile");
        Descriptor["ArtifactHashes"] = std::move(Hashes);
        Require(Descriptor == Expected, "PackageMismatch");
        Result->Descriptor = Descriptor.dump(); Result->Digest = Hash(Result->Descriptor);
        Charge(Retained, Result->Descriptor.capacity() * 3 + 65536, Limit);
        Result->RetainedBytes = Retained; Result->Application = std::move(Archive);
        return Result;
    }
    static bool Debug(const std::filesystem::path& Manifest, const std::filesystem::path& Package,
        const std::filesystem::path& Output, std::string& Error) {
        auto Archive = Open(Package);
        auto Release = Load(Archive, Error, false); if (!Release) return false;
        auto Sources = Prepare(Manifest, {}, Error); if (!Sources) return false;
        Require(Sources->GetDescriptor() == Release->GetSources().GetDescriptor(), "DebugBuildMismatch");
        Options Profile; Profile.Optimization = 2; Profile.Debug = 2;
        auto Debug = Compile(Sources, Profile, Error); if (!Debug) return false;
        Json Index{{"Format", "LUI-LPAC-DEBUG"}, {"Version", 1}, {"PackageSha256", Hash(Archive->Bytes)},
            {"PackageDigest", Hash(Archive->Index)}, {"LuauRevision", LUI_PROJECT_LUAU_REVISION}, {"Modules", Json::array()}};
        std::map<std::string, std::string> Members;
        for (const auto& Pair : Sources->GetSources()) {
            const auto SourceMember = "Sources/" + Hash(Pair.first) + ".luau";
            const auto Member = "Modules/" + Hash(Pair.first) + ".luauc";
            const auto& Artifact = Debug->GetArtifacts().at(Pair.first);
            Index["Modules"].push_back({{"Id", Pair.first}, {"SourceMember", SourceMember}, {"SourceSha256", Pair.second.Hash},
                {"Member", Member}, {"Sha256", Artifact.Hash}, {"Bytes", Artifact.Bytes.size()}});
            Members.emplace(SourceMember, Pair.second.Bytes); Members.emplace(Member, Artifact.Bytes);
        }
        Members.emplace("LuiDebug.json", Index.dump()); WriteArchive(Members, Output); return true;
    }
    static bool VerifyDebug(const std::filesystem::path& Package, const std::filesystem::path& Sidecar, std::string& Error) {
        auto Archive = Open(Package), Debug = OpenContainer(Sidecar, "LuiDebug.json");
        auto Release = Load(Archive, Error, false); if (!Release) return false;
        auto Index = ParseJson(Debug->Index);
        Shape(Index, {"Format", "Version", "PackageSha256", "PackageDigest", "LuauRevision", "Modules"});
        Require(Index.dump() == Debug->Index && Index.at("Format") == "LUI-LPAC-DEBUG" && Index.at("Version") == 1 &&
            Index.at("LuauRevision") == LUI_PROJECT_LUAU_REVISION && Index.at("PackageSha256") == Hash(Archive->Bytes) &&
            Index.at("PackageDigest") == Hash(Archive->Index), "DebugBuildMismatch");
        Require(Index.at("Modules").is_array() && Index.at("Modules").size() == Release->GetArtifacts().size(), "DebugBuildMismatch");
        struct DebugReader : SourceReader {
            const ApplicationArchive& Archive;
            std::map<std::string, std::string> Sources;
            explicit DebugReader(const ApplicationArchive& Input) : Archive(Input) {}
            void Validate(const std::string& Path) const override { Require(Sources.count(Path) || Archive.Entries.count(Path), "MissingFile"); }
            FileData Read(const std::string& Path, size_t Maximum, const std::function<bool()>& = {}) const override {
                Validate(Path); auto Found = Sources.find(Path);
                auto Bytes = Found == Sources.end() ? Archive.Read(Path, Maximum) : Found->second;
                Require(Bytes.size() <= Maximum, "LimitExceeded"); return {std::move(Bytes), "Debug:" + Path};
            }
        } Reader(*Archive);
        std::set<std::string> Members{"LuiDebug.json"};
        for (const auto& Module : Index.at("Modules")) {
            Shape(Module, {"Id", "SourceMember", "SourceSha256", "Member", "Sha256", "Bytes"});
            const auto Id = Text(Module.at("Id"), 640), SourceMember = Text(Module.at("SourceMember")), Member = Text(Module.at("Member"));
            const auto* Source = Release->GetSources().GetSource(Id);
            Require(Source && SourceMember == "Sources/" + Hash(Id) + ".luau" && Member == "Modules/" + Hash(Id) + ".luauc" &&
                Members.insert(SourceMember).second && Members.insert(Member).second, "DebugBuildMismatch");
            auto Bytes = Debug->Read(SourceMember, Limits{}.FileBytes);
            Require(Hash(Bytes) == Source->Hash && Module.at("SourceSha256") == Source->Hash, "DebugBuildMismatch");
            Require(Reader.Sources.emplace(Source->StagedPath, std::move(Bytes)).second, "DebugBuildMismatch");
        }
        Require(Members.size() == Debug->Entries.size(), "UnexpectedFile");
        auto Sources = Internal::PrepareSources(Reader, "lui.json", {}, Error); if (!Sources) return false;
        Require(Sources->GetDescriptor() == Release->GetSources().GetDescriptor(), "DebugBuildMismatch");
        Options Profile; Profile.Optimization = 2; Profile.Debug = 2;
        auto Compiled = Compile(Sources, Profile, Error); if (!Compiled) return false;
        for (const auto& Module : Index.at("Modules")) {
            const auto& Artifact = Compiled->GetArtifacts().at(Module.at("Id").get<std::string>());
            const auto Bytes = Debug->Read(Module.at("Member").get<std::string>(), Limits{}.ArtifactBytes);
            Require(Bytes.size() == Size(Module.at("Bytes"), Limits{}.ArtifactBytes) && Hash(Bytes) == Artifact.Hash &&
                Module.at("Sha256") == Artifact.Hash, "DebugBuildMismatch");
        }
        return true;
    }
};
bool BuildApplication(const std::filesystem::path& Manifest, const std::filesystem::path& Output,
    const std::string& Name, const std::string& Version, const Options& Settings, std::string& Error, const std::string& NativeTarget) {
    return Guard(Error, [&] {
        Identity(Name, Version);
        Require(Settings.Optimization == 2 && Settings.Debug == 0, "InvalidOptions");
        PackageOptions Options; Options.Preparation = Settings;
        auto Package = CapturePackage(Manifest, Options, Error); if (!Package) return false;
        const auto& Snapshot = Package->GetPrepared();
        const bool Native = !Snapshot.GetSources().GetNativeBinaries().empty();
        if (Native) {
            Require(NativeTarget == "WindowsX64" || NativeTarget == "LinuxX64", "NativeTargetRequired");
            for (const auto& Pair : Snapshot.GetSources().GetNativeBinaries()) Require(Pair.second.Platform == NativeTarget, "IncompatibleNativePlatform");
        } else Require(NativeTarget.empty(), "InvalidNativePackage");
        const auto Descriptor = ParseJson(Snapshot.GetDescriptor());
        Json Index{{"Format", "LUI-LPAC"}, {"Version", 1}, {"Identity", Name}, {"ApplicationVersion", Version},
            {"RuntimeContract", "LuiProjectV1"}, {"LuauRevision", LUI_PROJECT_LUAU_REVISION}, {"BytecodeVersion", LBC_VERSION_TARGET},
            {"Descriptor", Descriptor}, {"Modules", Json::array()}, {"Files", Json::array()}};
        if (Native) { Index["Version"] = 2; Index["NativeTarget"] = NativeTarget; }
        std::map<std::string, std::string> Members;
        for (const auto& Pair : Snapshot.GetArtifacts()) {
            const auto& Source = Snapshot.GetSources().GetSources().at(Pair.first);
            const auto Member = "Modules/" + Hash(Pair.first) + ".luauc";
            Index["Modules"].push_back({{"Id", Pair.first}, {"Path", Source.StagedPath}, {"SourceSha256", Source.Hash},
                {"Member", Member}, {"Sha256", Pair.second.Hash}, {"Bytes", Pair.second.Bytes.size()}});
            Members.emplace(Member, Pair.second.Bytes);
        }
        const auto Assets = Descriptor.at("Manifest").at("Assets").get<std::vector<std::string>>();
        for (const auto& Pair : Package->GetFiles()) {
            Index["Files"].push_back({{"Path", Pair.first}, {"Role", std::find(Assets.begin(), Assets.end(), Pair.first) != Assets.end() ? "Resource" : "Metadata"},
                {"Sha256", Pair.second.Hash}, {"Bytes", Pair.second.Bytes.size()}});
            Require(Members.emplace(Pair.first, Pair.second.Bytes).second);
        }
        for (const auto& Pair : Snapshot.GetSources().GetNativeBinaries()) {
            Index["Files"].push_back({{"Path", Pair.first}, {"Role", "Native"}, {"Sha256", Pair.second.Hash}, {"Bytes", Pair.second.Bytes.size()}});
            Require(Members.emplace(Pair.first, Pair.second.Bytes).second);
        }
        auto IndexBytes = Index.dump(); Require(IndexBytes.size() <= MaximumIndex, "LimitExceeded");
        Require(Members.emplace(IndexName, std::move(IndexBytes)).second);
        WriteArchive(Members, Output); return true;
    });
}
std::string ReadPublisherKey(const std::filesystem::path& Path) {
    auto Key = ReadKey(Path, false); std::string Bytes(32, '\0'); size_t Size = Bytes.size();
    Require(EVP_PKEY_get_raw_public_key(Key.get(), reinterpret_cast<unsigned char*>(Bytes.data()), &Size) == 1 && Size == 32, "InvalidPublisherKey");
    return Bytes;
}
bool BuildApplicationDebug(const std::filesystem::path& Manifest, const std::filesystem::path& Package,
    const std::filesystem::path& Output, std::string& Error) {
    return Guard(Error, [&] { return ApplicationCapture::Debug(Manifest, Package, Output, Error); });
}
bool VerifyApplicationDebug(const std::filesystem::path& Package, const std::filesystem::path& Debug, std::string& Error) {
    return Guard(Error, [&] { return ApplicationCapture::VerifyDebug(Package, Debug, Error); });
}
bool SignApplication(const std::filesystem::path& Package, const std::filesystem::path& PrivatePem,
    const std::filesystem::path& Signature, std::string& Error) {
    return Guard(Error, [&] {
        auto Archive = ApplicationCapture::Open(Package);
        // Validate all covered bytes/contracts before signing. No VM entry.
        if (!ApplicationCapture::Load(Archive, Error, false)) return false;
        auto Key = ReadKey(PrivatePem, true); Context Sign(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        const auto Message = std::string(Domain) + Archive->GetIndex();
        std::string Bytes(64, '\0'); size_t Size = Bytes.size();
        Require(Sign && EVP_DigestSignInit(Sign.get(), nullptr, nullptr, nullptr, Key.get()) == 1 &&
            EVP_DigestSign(Sign.get(), reinterpret_cast<unsigned char*>(Bytes.data()), &Size,
                reinterpret_cast<const unsigned char*>(Message.data()), Message.size()) == 1 && Size == 64, "SigningFailed");
        WriteFile(Signature, Bytes); return true;
    });
}
std::string InspectApplication(const std::filesystem::path& Package, std::string& Error) {
    return Guard(Error, [&] { return ApplicationCapture::Open(Package)->GetIndex(); });
}
std::shared_ptr<const CompiledSnapshot> LoadApplication(const std::filesystem::path& Package,
    const ApplicationTrust& Trust, std::string& Error, const std::function<void(std::string_view)>& Observe) {
    return Guard(Error, [&]() -> std::shared_ptr<const CompiledSnapshot> {
        auto Archive = ApplicationCapture::Open(Package);
        if(Observe) Observe("ArchiveCaptured");
        ApplicationCapture::Verify(*Archive, Trust);
        if(Observe) Observe("PublisherVerified");
        auto Result=ApplicationCapture::Load(std::move(Archive), Error);
        if(Observe && Result) Observe("SnapshotAdmitted");
        return Result;
    });
}
}
