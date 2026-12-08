#include "Resolve.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dpapi.h>
#endif
using namespace Lui::Credentials;
namespace {
int Failures=0;
void Check(bool Value,const char* Message){if(!Value){++Failures;std::fprintf(stderr,"[LUI:CredentialsTest] %s\n",Message);}}
void Write(const std::filesystem::path& Path,const std::vector<char>& Bytes){std::ofstream File(Path,std::ios::binary);File.write(Bytes.data(),Bytes.size());}
}
int main() {
#if defined(_WIN32)
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
#endif
    const auto Root=std::filesystem::temp_directory_path()/("LuiCredentials-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!std::filesystem::create_directory(Root))return 1;
    const auto File=Root/"Synthetic";Secret Value;const std::string Expected="LUI_SYNTHETIC_CREDENTIAL_ONLY\n";
    Write(File,{Expected.begin(),Expected.end()});
    Check(Resolve(Kind::File,File.u8string(),Value)==Status::Ok && Value.Size()==Expected.size() && std::string(Value.Data())==Expected,"exact native file value changed");
    Secret Moved=std::move(Value);Check(std::string(Moved.Data())==Expected && Value.Empty(),"owned credential transfer failed");
    Check(Resolve(Kind::File,"relative",Moved)==Status::InvalidReference && Moved.Empty(),"invalid reference retained prior credential");
    Write(File,{'a','\0','b'});Check(Resolve(Kind::File,File.u8string(),Value)==Status::InvalidSecret && Value.Empty(),"embedded NUL accepted");
    Write(File,std::vector<char>(4097,'x'));Check(Resolve(Kind::File,File.u8string(),Value)==Status::InvalidSecret,"oversized credential accepted");
    Check(Resolve(Kind::Supervisor,"../escape",Value)==Status::InvalidReference,"supervisor credential traversal accepted");
#if defined(_WIN32)
    DATA_BLOB Plain{static_cast<DWORD>(Expected.size()),reinterpret_cast<BYTE*>(const_cast<char*>(Expected.data()))},Protected{};
    const bool ProtectedOk=CryptProtectData(&Plain,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&Protected)!=0;
    Check(ProtectedOk,"current-identity noninteractive protection unavailable");
    if(ProtectedOk) {
        std::vector<char> Bytes(reinterpret_cast<char*>(Protected.pbData),reinterpret_cast<char*>(Protected.pbData)+Protected.cbData);LocalFree(Protected.pbData);
        Write(File,Bytes);Check(Resolve(Kind::WindowsDpapi,File.u8string(),Value)==Status::Ok && std::string(Value.Data())==Expected,"current-identity DPAPI consumption failed");
        Bytes[Bytes.size()/2]^=1;Write(File,Bytes);Check(Resolve(Kind::WindowsDpapi,File.u8string(),Value)==Status::InvalidSecret && Value.Empty(),"tampered protected credential accepted");
    }
#else
    Check(Resolve(Kind::WindowsDpapi,File.u8string(),Value)==Status::Unsupported,"unsupported credential mechanism silently substituted");
    Write(File,{Expected.begin(),Expected.end()});
    setenv("CREDENTIALS_DIRECTORY",Root.c_str(),1);
    Check(Resolve(Kind::Supervisor,"Synthetic",Value)==Status::Ok && std::string(Value.Data())==Expected,"supervisor reference failed");
    const auto Link=Root/"Link";std::filesystem::create_symlink(File,Link);
    Check(Resolve(Kind::File,Link.string(),Value)==Status::Ok,"legacy regular-file symlink compatibility changed");
    Check(Resolve(Kind::Supervisor,"Link",Value)!=Status::Ok,"supervisor reference followed an unapproved link");
    unsetenv("CREDENTIALS_DIRECTORY");Check(Resolve(Kind::Supervisor,"Synthetic",Value)==Status::Unavailable && Value.Empty(),"missing supervisor context retained a secret");
#endif
    const auto Resolved=std::filesystem::weakly_canonical(Root);
    const auto Parent=std::filesystem::weakly_canonical(std::filesystem::temp_directory_path());
    if(Resolved.parent_path()==Parent && Resolved.filename().string().rfind("LuiCredentials-",0)==0)std::filesystem::remove_all(Resolved);
    else Check(false,"owned temporary cleanup target changed");
    if(!Failures)std::puts("[LUI:CredentialsTest] bounded native resolution, exact bytes, ownership and failure clearing passed");
    return Failures?1:0;
}
