#include "../firmware/PocketSPL/ImageRoute.h"
#include <cassert>
#include <string>
#include <iostream>
int main(){
 int count=0;
 for(const auto& role:{"","M","S","MS","SM"})for(char board:{'M','S'})for(bool active:{false,true}){
  std::string data="PPS1S-USB-X/7;PS1S-USB-";
  for(char code:std::string(role))data+=std::string("PS1S-USB-")+code+"/2.1.14;";
  bool allow=active && std::string(role)==std::string(1,board);
#ifndef POCKETSPL_INTEGRATED
  allow=allow||!*role;
#endif
  for(unsigned split=0;split<=data.size();++split){
   ImageRoute r;
   auto p=(const uint8_t*)data.data();
   r.feed(p,split);r.feed(p+split,data.size()-split);
   assert(r.accepts(board,active)==allow);
   assert(!r.accepts('?',active));
   r.reset();
   for(size_t i=0;i<data.size();i++)r.feed(p+i,1);
   assert(r.accepts(board,active)==allow);
   ++count;
  }
 }
 std::cout<<count<<" image route cases passed\n";
}
