#pragma once
#include <cstddef>
#include <cstdint>

namespace Lui::PostgreSQL {
// nlohmann's default UTF-8 JSON encoding: quotes/backslash and the five short
// control escapes occupy two bytes; other ASCII controls occupy six. Count
// before copying a field. The caller retains its bounded envelope allowance.
inline bool AddJsonStringBytes(uint64_t& Used,uint64_t Limit,const char* Data,size_t Length) {
    if(Used>Limit || Limit-Used<2 || Length>Limit-Used-2)return false;
    uint64_t Bytes=2;
    for(size_t Index=0;Index<Length;++Index) {
        const auto Value=static_cast<unsigned char>(Data[Index]);
        const uint64_t Width=Value=='"'||Value=='\\'||Value=='\b'||Value=='\f'||Value=='\n'||Value=='\r'||Value=='\t'?2:Value<0x20?6:1;
        if(Width>Limit-Used-Bytes)return false;
        Bytes+=Width;
    }
    Used+=Bytes;return true;
}
}
