#include "Resolve.h"
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dpapi.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace Lui::Credentials {
namespace {
constexpr size_t MaximumSecret=4096,MaximumProtected=65536;
void Erase(std::vector<char>& Value) noexcept {
    volatile char* Bytes=Value.empty()?nullptr:Value.data();
    for(size_t Index=0;Index<Value.size();++Index)Bytes[Index]=0;
    Value.clear();
}
struct Buffer {
    std::vector<char> Bytes;
    ~Buffer(){Erase(Bytes);}
};
Status Read(const std::filesystem::path& Path,size_t Maximum,Buffer& Output,bool LegacyFile) {
    if(!Path.is_absolute())return Status::InvalidReference;
#if defined(_WIN32)
    const auto Text=Path.native();
    // Secrets are local regular files. Never open a device, UNC share, directory
    // or reparse target while resolving a startup credential.
    if(!LegacyFile && (Text.size()<3 || Text[1]!=L':' || (Text[2]!=L'\\' && Text[2]!=L'/')))return Status::InvalidReference;
    HANDLE Raw=CreateFileW(Text.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,(LegacyFile?0:FILE_FLAG_OPEN_REPARSE_POINT)|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(Raw==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_ACCESS_DENIED?Status::Denied:Status::Unavailable;
    struct File {HANDLE Value;~File(){CloseHandle(Value);}} Owned{Raw};
    FILE_ATTRIBUTE_TAG_INFO Attributes{};LARGE_INTEGER Size{};
    if(GetFileType(Raw)!=FILE_TYPE_DISK || !GetFileInformationByHandleEx(Raw,FileAttributeTagInfo,&Attributes,sizeof(Attributes)) ||
       (Attributes.FileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) || !GetFileSizeEx(Raw,&Size) || Size.QuadPart<0 || static_cast<uint64_t>(Size.QuadPart)>Maximum)return Status::InvalidSecret;
    // Reserve the native terminator before reading plaintext. Appending it later
    // must not leave an unwiped plaintext allocation behind during reallocation.
    Output.Bytes.reserve(static_cast<size_t>(Size.QuadPart)+1);
    Output.Bytes.resize(static_cast<size_t>(Size.QuadPart));DWORD Count=0;
    if(!ReadFile(Raw,Output.Bytes.data(),static_cast<DWORD>(Output.Bytes.size()),&Count,nullptr) || Count!=Output.Bytes.size())return Status::Unavailable;
#else
    int Raw=open(Path.c_str(),O_RDONLY|O_CLOEXEC|(LegacyFile?0:O_NOFOLLOW)|O_NONBLOCK);
    if(Raw<0)return errno==EACCES?Status::Denied:Status::Unavailable;
    struct File {int Value;~File(){close(Value);}} Owned{Raw};
    struct stat Info{};
    if(fstat(Raw,&Info) || !S_ISREG(Info.st_mode) || Info.st_size<0 || static_cast<uint64_t>(Info.st_size)>Maximum)return Status::InvalidSecret;
    Output.Bytes.reserve(static_cast<size_t>(Info.st_size)+1);
    Output.Bytes.resize(static_cast<size_t>(Info.st_size));size_t Offset=0;
    while(Offset<Output.Bytes.size()) {
        const auto Count=read(Raw,Output.Bytes.data()+Offset,Output.Bytes.size()-Offset);
        if(Count<0 && errno==EINTR)continue;
        if(Count<=0)return Status::Unavailable;
        Offset+=static_cast<size_t>(Count);
    }
#endif
    return Status::Ok;
}
}
void Secret::Clear() noexcept {Erase(Bytes);}
Status Resolve(Kind Source,const std::string& Reference,Secret& Output) {
    Output.Clear();
    if(Reference.empty() || Reference.size()>4096 || Reference.find('\0')!=std::string::npos)return Status::InvalidReference;
    std::filesystem::path Path;
    if(Source==Kind::Supervisor) {
        if(Reference.size()>64 || !std::all_of(Reference.begin(),Reference.end(),[](unsigned char C){return (C>='a'&&C<='z')||(C>='A'&&C<='Z')||(C>='0'&&C<='9')||C=='_'||C=='-';}))return Status::InvalidReference;
        const auto* Directory=std::getenv("CREDENTIALS_DIRECTORY");
        if(!Directory || !*Directory)return Status::Unavailable;
        Path=std::filesystem::u8path(Directory)/Reference;
    } else Path=std::filesystem::u8path(Reference);
    if(Source==Kind::WindowsDpapi) {
#if !defined(_WIN32)
        return Status::Unsupported;
#endif
    }
    Buffer Input;
    const auto Result=Read(Path,Source==Kind::WindowsDpapi?MaximumProtected:MaximumSecret,Input,Source==Kind::File);
    if(Result!=Status::Ok)return Result;
    if(Source==Kind::WindowsDpapi) {
#if defined(_WIN32)
        DATA_BLOB Protected{static_cast<DWORD>(Input.Bytes.size()),reinterpret_cast<BYTE*>(Input.Bytes.data())},Plain{};
        if(!CryptUnprotectData(&Protected,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&Plain))return Status::InvalidSecret;
        struct Released {
            DATA_BLOB& Value;
            ~Released(){if(Value.pbData){SecureZeroMemory(Value.pbData,Value.cbData);LocalFree(Value.pbData);}}
        } Owned{Plain};
        if(!Plain.cbData || Plain.cbData>MaximumSecret || std::find(Plain.pbData,Plain.pbData+Plain.cbData,0)!=Plain.pbData+Plain.cbData)return Status::InvalidSecret;
        Output.Bytes.reserve(static_cast<size_t>(Plain.cbData)+1);
        Output.Bytes.assign(reinterpret_cast<char*>(Plain.pbData),reinterpret_cast<char*>(Plain.pbData)+Plain.cbData);
#endif
    } else {
        if(Input.Bytes.empty() || std::find(Input.Bytes.begin(),Input.Bytes.end(),'\0')!=Input.Bytes.end())return Status::InvalidSecret;
        Output.Bytes=std::move(Input.Bytes);
    }
    Output.Bytes.push_back('\0');return Status::Ok;
}
}
