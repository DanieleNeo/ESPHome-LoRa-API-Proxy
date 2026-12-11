#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
namespace esphome::lora_api_node {
// Return 1 for valid fix, 0 for explicit no-fix, -1 for unrelated/corrupt input.
inline int rmc_fix(const std::vector<uint8_t>& b){
 if(b.size()<12||b[0]!='$'||b[3]!='R'||b[4]!='M'||b[5]!='C'||b[6]!=',')return -1;
 size_t star=1;uint8_t checksum=0;for(;star<b.size()&&b[star]!='*';++star)checksum^=b[star];
 if(star+2>=b.size())return -1;
 auto hex=[](uint8_t c)->int{if(c>='0'&&c<='9')return c-'0';if(c>='A'&&c<='F')return c-'A'+10;if(c>='a'&&c<='f')return c-'a'+10;return -1;};
 int a=hex(b[star+1]),z=hex(b[star+2]);if(a<0||z<0||checksum!=((a<<4)|z))return -1;
 size_t comma=7;while(comma<star&&b[comma]!=',')++comma;
 if(comma+2>=star||b[comma+2]!=',')return -1;
 return b[comma+1]=='A'?1:b[comma+1]=='V'?0:-1;
}
}
