#pragma once
#include <string>
#include <utility>
#include <vector>

// Private trusted-host input. No secret-returning Luau or public native API.
namespace Lui::Credentials {
enum class Kind { File, WindowsDpapi, Supervisor };
enum class Status { Ok, InvalidReference, Unavailable, Denied, InvalidSecret, Unsupported };
class Secret {
public:
    Secret() = default;
    Secret(const Secret&) = delete;
    Secret& operator=(const Secret&) = delete;
    Secret(Secret&& Other) noexcept : Bytes(std::move(Other.Bytes)) {}
    Secret& operator=(Secret&& Other) noexcept {
        if (this != &Other) { Clear(); Bytes=std::move(Other.Bytes); }
        return *this;
    }
    ~Secret() { Clear(); }
    const char* Data() const { return Bytes.empty()?"":Bytes.data(); }
    size_t Size() const { return Bytes.empty()?0:Bytes.size()-1; }
    bool Empty() const { return Size()==0; }
private:
    std::vector<char> Bytes;
    void Clear() noexcept;
    friend Status Resolve(Kind Source,const std::string& Reference,Secret& Output);
};
// Resolve once before provider admission. Owned buffers are erased on failure /
// retirement; OS and client-library copies have their own lifetimes.
Status Resolve(Kind Source,const std::string& Reference,Secret& Output);
}
