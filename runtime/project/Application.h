#pragma once
#include "Project.h"

namespace Lui::Project {
// V1 portable bytecode; V2 adds explicit single-platform captured native images.
// ZIP stored members, no archive extraction or source overrides.
// Trust is host-owned: raw Ed25519 public key, never a key from the archive.
struct ApplicationTrust {
    std::string PublicKey, Signature;
    std::string Identity, Version; // Optional exact host deployment policy.
};
class ApplicationArchive {
public:
    const std::string& GetIndex() const { return Index; }
    size_t GetBytes() const { return Bytes.size(); }
    std::string ReadResource(const std::string& Name) const;
private:
    std::string Bytes, Index;
    std::map<std::string, unsigned> Entries, Resources;
    std::string Read(const std::string& Name, size_t Maximum) const;
    friend struct ApplicationCapture;
};
// Package build/sign/inspect are data-only and never enter a VM.
bool BuildApplication(const std::filesystem::path& Manifest, const std::filesystem::path& Output,
    const std::string& Identity, const std::string& Version, const Options&, std::string& Error,
    const std::string& NativeTarget = {});
bool BuildApplicationDebug(const std::filesystem::path& Manifest, const std::filesystem::path& Package,
    const std::filesystem::path& Output, std::string& Error);
bool VerifyApplicationDebug(const std::filesystem::path& Package, const std::filesystem::path& Debug, std::string& Error);
bool SignApplication(const std::filesystem::path& Package, const std::filesystem::path& PrivatePem,
    const std::filesystem::path& Signature, std::string& Error);
std::string ReadPublisherKey(const std::filesystem::path& PublicPem);
std::string InspectApplication(const std::filesystem::path& Package, std::string& Error);
std::shared_ptr<const CompiledSnapshot> LoadApplication(const std::filesystem::path& Package,
    const ApplicationTrust&, std::string& Error,
    const std::function<void(std::string_view)>& Observe = {});
}
