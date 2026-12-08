#include "ResultSize.h"
#include <nlohmann/json.hpp>
#include <cstdio>
#include <string>
#include <vector>
int main() {
    std::vector<std::string> Values{"", "ordinary CAD text", "quotes\" and \\slashes", u8"Éclair 🧪"};
    std::string Controls;for(int Byte=0;Byte<128;++Byte)Controls.push_back(static_cast<char>(Byte));Values.push_back(Controls);
    Values.emplace_back(262144,'x');Values.emplace_back(1024,'\1');
    for(const auto& Value:Values) {
        const auto Encoded=nlohmann::json(Value).dump().size();
        uint64_t Used=17;
        if(!Lui::PostgreSQL::AddJsonStringBytes(Used,17+Encoded,Value.data(),Value.size()) || Used!=17+Encoded)return 1;
        Used=17;if(Lui::PostgreSQL::AddJsonStringBytes(Used,16+Encoded,Value.data(),Value.size()) || Used!=17)return 1;
    }
    uint64_t Used=4096;if(Lui::PostgreSQL::AddJsonStringBytes(Used,4096,"",0))return 1;
    std::puts("[LUI:PostgreSQLResultTest] exact serializer sizes, UTF-8, escapes and unchanged rejection credit passed");
    return 0;
}
