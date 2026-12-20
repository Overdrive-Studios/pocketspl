#pragma once
#include <stddef.h>
#include <stdint.h>

// Compatibility only. Signature, digest, board and flash size are checked separately.
// Keep matching across upload chunks, including a marker split after its last slash.
class ImageRoute {
  unsigned seen=0, pos=0, candidate=0;
public:
  void reset(){ *this=ImageRoute{}; }
  void feed(const uint8_t* data,size_t n){
    const char prefix[]="PS1S-USB-";
    while(n--){
      const uint8_t c=*data++;
      if(pos<sizeof(prefix)-1){
        if(c==prefix[pos]){++pos;continue;}
      }else if(pos==sizeof(prefix)-1 && (c=='M'||c=='S')){
        candidate=c=='M'?1:2;++pos;continue;
      }else if(pos==sizeof(prefix)&&c=='/'){
        ++pos;continue;
      }else if(pos==sizeof(prefix)+1 && c>='0' && c<='9'){
        seen|=candidate;
      }
      pos=c=='P'?1:0;
    }
  }
  bool accepts(char board,bool provisioned) const {
    const unsigned expected=board=='M'?1:board=='S'?2:0;
    if(!expected)return false;
#ifdef POCKETSPL_INTEGRATED
    return provisioned && seen==expected;
#else
    // Existing integrated units may receive a signed migration via the old UI.
    return seen==0 || (provisioned && seen==expected);
#endif
  }
};
