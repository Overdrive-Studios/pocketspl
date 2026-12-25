// ---------- PS-1S: meter board + display board, joined by the cable ----------
static string lic86(86,'A');
#ifdef POCKETSPL_INTEGRATED
int ps1s(){ system("mkdir -p shots");
 sim::nvs["hwModel"]=Val{'u',string(1,2)}; sim::nvs["wired"]=Val{'u',string(1,1)}; signNvs["builtIn"]=Val{'u',string(1,1)}; sim::sigOk=true; WiFi.air=sgn::WiFi.air={{"Venue \xC3\xA9 5G","pass word\"1",-50}}; WiFi.stations=1;
 sim::levelDb=72; power(); run(9); SHOWS(72,0); panel("ps1s_green");
 // follows the level, and the colours change where the meter's do
 for(double L:{60.,88.,(double)amberFrom+1,(double)redFrom+1,113.}){sim::levelDb=L;run(4);SHOWS(L,L>=redFrom?2:L>=amberFrom?1:0);} panel("ps1s_red");
 { sim::levelDb=60;run(4);uint64_t t=sim::us;sim::levelDb=110;while(sgn::displayDb<100&&sim::us-t<3000000)run(.01);CHECK(sim::us-t<900000,"a jump shows after %.2f s",(sim::us-t)/1e6);
   sim::levelDb=60;run(1);CHECK(sgn::held==2||sgn::displayDb<redFrom,"colour hold");run(4);SHOWS(60,0); }
 // limit alarm on this model: the sign uses the limit's own amber and red
 phone("/api/set",{{"limOn","1"},{"limDb","85"},{"limGap","3"},{"limWin","0"},{"limW","0"}}); sim::levelDb=83;run(5);SHOWS(83,1); sim::levelDb=87;run(5);SHOWS(87,2); { run(60); auto j=phone("/api/state").body; CHECK(field(j,"st")=="2","the limit alarm itself: %s",field(j,"st").c_str()); } phone("/api/set",{{"limOn","0"}}); sim::levelDb=70;run(5);SHOWS(70,0);
 // mic unplugged, cable pulled, cable damaged
 sim::micDead=true;run(5);IS(S_FAULT);panel("ps1s_mic");sim::micDead=false;run(8);SHOWS(70,0);
 { cableOn=false;uint64_t t=sim::us;while(ON(S_LEVEL)&&sim::us-t<5000000)run(.02);CHECK(sim::us-t<1000000,"stale reading shown for %.2f s after the cable came off",(sim::us-t)/1e6);IS(S_NOSIG);run(30);IS(S_NOSIG);cableOn=true;run(2);SHOWS(70,0); }
 { int wrong=0,n=0;noise1=400;watch=[&]{if(ON(S_LEVEL)){n++;if(fabs(sgn::displayDb-70)>1.5)wrong++;}};run(300);watch=nullptr;noise1=0;CHECK(n>1000&&!wrong,"a noisy cable showed a wrong number %d times of %d",wrong,n);run(2);SHOWS(70,0); }
 // WiFi details go to the display over the cable, and the meter hears it worked
 auto j=phone("/api/join",{{"ssid","Venue \xC3\xA9 5G"},{"pass","pass word\"1"},{"display","1"}},HTTP_POST).body; run(25); CHECK(::WiFi.conn,"meter joined"); CHECK(sgn::WiFi.conn,"display joined (%s)",sgn::wSsid.c_str()); CHECK(string(displayNetworkStatus())=="Display WiFi connected","meter says: %s",displayNetworkStatus()); CHECK(signNvs.count("cableNet"),"saved on the display"); SHOWS(70,0);
 run(10);CHECK(lanLive,"the display reports in over WiFi"); bool listed=false;for(auto&x:signsSeen)listed|=string(x.sn)==sgn::serialNo.c_str()&&string(x.k)==sgn::updKey;CHECK(listed,"known by its serial and key");
 { sgn::WiFi.air.clear();sgn::WiFi.conn=false;int b=sgn::WiFi.begins;run(300);CHECK(sgn::WiFi.begins>b+1,"tries again on a long outage");SHOWS(70,0);CHECK(string(displayNetworkStatus()).find("offline")!=string::npos,"%s",displayNetworkStatus());sgn::WiFi.air=::WiFi.air;run(130);CHECK(sgn::WiFi.conn,"back on"); }
 // Workshop over the display's USB port: both versions, mic calibration on the meter board through the cable
 string a=bridge("!!S INFO"),b=bridge("!!M INFO"); CHECK(a==string("PS1S-USB-S/")+SIGN_VERSION+";","%s",a.c_str()); CHECK(b=="PS1S-USB-M/" FW_VERSION ";","%s",b.c_str());
 { sim::levelDb=95;string k=bridge("!!M CAL?");CHECK(k.rfind("KEY 112233445566 ",0)==0,"%s",k.c_str());k=bridge("!!M CAL94 "+lic86);CHECK(k=="STARTED","%s",k.c_str());run(7.5);for(int i=0;i<8&&(k=bridge("!!M CALSTATUS"))=="WAIT";i++)run(.5);CHECK(k.rfind("OFFSET -",0)==0&&fabs(stod(k.substr(7))+1)<.06,"%s",k.c_str());k=bridge("!!M CALSAVE "+lic86);CHECK(k.rfind("SAVED -",0)==0,"%s",k.c_str());CHECK(factoryCalSet&&fabs(factoryCal+1)<.06,"factory %.2f",factoryCal);sim::levelDb=75;run(5);SHOWS(74,0); }
 { sim::sigOk=false;string k=bridge("!!M CAL?");k=bridge("!!M CAL94 "+lic86);CHECK(k=="REFUSED","unsigned calibration: %s",k.c_str());sim::sigOk=true; }
 usb("test",3);CHECK(sgn::testMode,"test picture");panel("ps1s_test");CHECK(bridge("!!M INFO")=="MODEL","no service during the test picture");usb("test off");run(3);SHOWS(74,0);
 // a stuck test picture ends by itself
 usb("test");run(605);CHECK(!sgn::testMode,"left on");run(2);SHOWS(74,0);
 // updating the meter board through the display: refused when damaged or not newer, fine when right
 auto send=[&](char who,const string&fw,const string&v,int harmAt){ char h[65];uint32_t c=esp_rom_crc32_le(0,(uint8_t*)fw.data(),fw.size());memset(h,'0',64);h[64]=0;uint8_t q[4];memcpy(q,&c,4);char t[9];snprintf(t,9,"%02x%02x%02x%02x",q[0],q[1],q[2],q[3]);memcpy(h,t,8);string p=string("!!")+who+" "; string r=bridge(p+"BEGIN "+v+" "+std::to_string(fw.size())+" "+h+" "+lic86); if(r!="NEXT 0")return r; for(size_t i=0;i<fw.size();i+=192){string x;for(size_t k=i;k<std::min(fw.size(),i+192);k++){char z[3];snprintf(z,3,"%02x",(uint8_t)fw[k]^((int)k==harmAt));x+=z;}r=bridge(p+"DATA "+std::to_string(i)+" "+x);if(r!="NEXT "+std::to_string(std::min(fw.size(),i+192)))return r;} return bridge(p+"END"); };
 string body(1,(char)0xE9);for(int i=1;i<100500;i++)body+=(char)R(256); auto image=[&](char who,const string&v){string f=body;f.replace(5000,0,string("PS1S-USB-")+who+"/"+v+";");return f;};
 { string k=send('M',image('M',FW_VERSION),FW_VERSION,-1);CHECK(k=="VERSION","same version: %s",k.c_str());k=send('M',image('M',"9.9.9"),"9.9.9",60000);CHECK(k=="ERROR","one damaged byte: %s",k.c_str());k=send('M',image('S',"9.9.9"),"9.9.9",-1);CHECK(k=="ERROR","the display's file on the meter: %s",k.c_str());run(20);SHOWS(74,0); }
 { string k=bridge("!!M BEGIN 9.9.9 150000 "+string(64,'0')+" "+lic86);CHECK(k=="NEXT 0","%s",k.c_str());run(.5);CHECK(!lit(),"dark while it updates");run(25);SHOWS(74,0);CHECK(!Service::busy(),"a transfer that stops is given up"); }
 { string k=send('M',image('M',"9.9.9"),"9.9.9",-1);CHECK(k=="INSTALLED","%s",k.c_str());run(1);CHECK(fm->dead&&fm->why=="restart","the meter restarts into it");CHECK(::Update.d==image('M',"9.9.9"),"every byte landed");run(5);IS(S_NOSIG); }
 { string k=send('S',image('S',"9.9.9"),"9.9.9",-1);CHECK(k=="INSTALLED","display: %s",k.c_str());run(1);CHECK(fs->dead,"the display restarts into it"); }
 return 0; }

#else
int ps1s(){puts("needs the PS-1S build");return 1;}
#endif
// ---------- a standard meter and a stage sign on the venue's WiFi ----------
int stage(){ system("mkdir -p shots");
 sim::sigOk=true; WiFi.air=sgn::WiFi.air={{"Venue","password1",-50}}; auto put=[](std::map<string,Val>&m,const char*k,const string&v){m[k]=Val{'S',v};}; sim::nvs["wired"]=Val{'u',string(1,1)}; put(sim::nvs,"ns0","Venue");put(sim::nvs,"np0","password1"); put(signNvs,"ssid","Venue");put(signNvs,"pass","password1");
 onAir={{IPAddress(192,168,1,9),false},{IPAddress(192,168,1,50),true}}; sim::levelDb=76; power(); run(14); CHECK(::WiFi.conn&&sgn::WiFi.conn,"both on the venue WiFi"); SHOWS(76,0); panel("stage_green"); bool listed=false;for(auto&x:signsSeen)listed|=string(x.sn)==sgn::serialNo.c_str();CHECK(listed,"the meter lists it");
 for(double L:{55.,(double)amberFrom+1,(double)redFrom+2,101.,111.}){sim::levelDb=L;run(4);SHOWS(L,L>=redFrom?2:L>=amberFrom?1:0);if(L==101)panel("stage_101");} sim::levelDb=76;run(5);
 // two meters around and not paired: asks which one, never guesses
 { onAir.push_back({IPAddress(192,168,1,77),true});meterReachable=false;uint64_t t=sim::us;while(ON(S_LEVEL)&&sim::us-t<9000000)run(.05);CHECK(sim::us-t<2500000,"stale number for %.1f s after the network went",(sim::us-t)/1e6);run(8);meterReachable=true;run(12);IS(S_PAIR);panel("stage_pair"); }
 // pairing with the code on the screen: wrong three times closes it, right joins it
 auto invite=[&]{auto j=phone("/api/signs").body;if(j.find("invites")==string::npos)j=phone("/api/state").body;return field(j.substr(std::min(j.size(),j.find("invites"))),"id");};
 press(6,.3);run(6);CHECK(sgn::pairOpen,"tap opens pairing");panel("stage_code"); string id;for(auto&w:invitations)if(inviteFresh(w))id=w.handle.c_str(); CHECK(id.size()==16,"the phone sees the request");
 for(int i=0;i<3;i++){string wrong=sgn::screenCode;wrong[0]=wrong[0]=='9'?'0':wrong[0]+1;phone("/api/pairscreen",{{"id",id},{"code",wrong}},HTTP_POST);run(3);} CHECK(!sgn::pairOpen&&!sgn::pairedId.length(),"three wrong codes close it");
 press(6,.3);run(6);id="";for(auto&w:invitations)if(inviteFresh(w)&&w.status=="ready")id=w.handle.c_str();phone("/api/pairscreen",{{"id",id},{"code",sgn::screenCode}},HTTP_POST);run(4);CHECK(sgn::pairedId=="112233445566","paired to %s",sgn::pairedId.c_str());run(3);SHOWS(76,0);CHECK(signNvs["pair"].b=="112233445566","remembered");
 // the venue's WiFi goes for ten minutes, twice; the meter's power goes
 for(int k=0;k<2;k++){sgn::WiFi.conn=false;auto air=sgn::WiFi.air;sgn::WiFi.air.clear();run(3);IS(S_WIFI);run(600);sgn::WiFi.air=air;run(150);SHOWS(76,0);}
 // buttons
 { int b=sgn::bri;press(7,.2);CHECK(sgn::bri==(b+1)%4,"brightness");CHECK(signNvs["bri"].b[0]==sgn::bri,"kept");run(3);SHOWS(76,0);press(6,.02);run(1);CHECK(!sgn::pairOpen,"a bump isn't a tap"); }
 // the sign's own web page: only the right key and an approved, matching, newer file
 string fw(1,(char)0xE9);for(int i=1;i<120000;i++)fw+=(char)R(256);auto img=[&](const string&tag){string f=fw;f.replace(3000,0,tag);return f;};string good1=img("POCKETSPL-FW SIGN 9.9.9;");
 auto dig=[](const string&f){uint32_t c=esp_rom_crc32_le(0,(uint8_t*)f.data(),f.size());uint8_t q[4];memcpy(q,&c,4);char t[9];snprintf(t,9,"%02x%02x%02x%02x",q[0],q[1],q[2],q[3]);return string(t)+string(56,'0');};
 auto up=[&](const string&f,A over={},bool cut=false){A a{{"k",sgn::updKey},{"size",std::to_string(f.size())},{"release","9.9.9"},{"digest",dig(f)},{"approval",lic86}};for(auto&o:over)a[o.first]=o.second;auto r=toSign("/api/update",a,HTTP_POST,f,cut);return r.body;};
 CHECK(up(good1,{{"k","0000000000000000"}}).find("Locked")!=string::npos,"wrong key"); CHECK(up(good1,{{"release","2.0.0"}}).find("newer")!=string::npos,"older"); CHECK(up(good1,{{"digest",string(64,'1')}}).find("does not match")!=string::npos,"wrong file"); CHECK(up(img("POCKETSPL-FW PS-1 9.9.9;")).find("isn't stage sign")!=string::npos,"a meter's file"); CHECK(up(good1,{{"size","119000"}}).find("nvalid")!=string::npos,"longer than it said"); CHECK(up(good1,{{"size","200000"}}).find("Incomplete")!=string::npos,"shorter"); CHECK(up(img("POCKETSPL-FW SIGN 9.9.9;PS1S-USB-S/9.9.9;")).find("Wrong display family")!=string::npos,"a PS-1S display's file");
 sim::sigOk=false;CHECK(up(good1).find("newer Workshop-approved")!=string::npos,"unsigned");sim::sigOk=true; up(good1,{},true);run(3);CHECK(!sgn::updating,"cut off half way");run(5);SHOWS(76,0);
 // removing it in the app
 { string ip="192.168.4.2";auto r=phone("/api/removesign",{{"sn",sgn::serialNo.s},{"ip",ip}},HTTP_POST);CHECK(r.code==200,"%s",r.body.c_str());run(3);IS(S_PAIR);CHECK(signNvs["pair"].b=="OFF","stays removed after a restart");run(60);IS(S_PAIR); }
 // and back again with a code
 press(6,.3);run(6);id="";for(auto&w:invitations)if(inviteFresh(w)&&w.status=="ready")id=w.handle.c_str();phone("/api/pairscreen",{{"id",id},{"code",sgn::screenCode}},HTTP_POST);run(7);SHOWS(76,0);
 // automatic update while the venue is quiet: a damaged file is refused, the right one goes in
 sim::levelDb=40;run(8);SHOWS(40,0); string served=good1;served[70000]^=1; string auto1="{\"vs\":\"9.9.9\",\"fs\":\"Sign-9.9.9.bin\",\"ss\":"+std::to_string(good1.size())+",\"hs\":\""+dig(good1)+"\",\"gs\":\""+lic86+"\"}";
 sim::net=[&](const string&u,const string&){return u.find("auto.json")!=string::npos?sim::Net{200,auto1}:u.find("Sign-9.9.9.bin")!=string::npos?sim::Net{200,served}:sim::Net{404,""};};
 sgn::autoTriedAt=0;sgn::autoUpdate();CHECK(!fs->dead&&string(sgn::autoLast.c_str()).find("not installed")!=string::npos,"damaged: %s",sgn::autoLast.c_str()); served=good1;sgn::autoTriedAt=0;bool restarted=false;try{sgn::autoUpdate();}catch(sim::Restart&){restarted=true;}CHECK(restarted&&sgn::Update.d==good1&&signNvs["updTry"].b=="9.9.9","approved update installed");
 return 0; }

// ---------- random everything, both boards ----------
int pairfuzz(int seed,double secs){
#ifdef POCKETSPL_INTEGRATED
 sim::nvs["hwModel"]=Val{'u',string(1,2)};signNvs["builtIn"]=Val{'u',string(1,1)};
#else
 signNvs["ssid"]=Val{'S',"Venue"};signNvs["pass"]=Val{'S',"password1"};if(seed%3==0)signNvs["pair"]=Val{'S',"112233445566"};
#endif
 if(seed%5==0){static const char*K[]={"ssid","pass","meter","pair","sn","cableNet","updTry"};signNvs[K[R(7)]]=Val{'S',string(val())};if(signNvs.count("cableNet"))signNvs["cableNet"].t='B';} if(seed%7==0)signNvs["setup"]=Val{'u',string(1,1)};
 sim::nvs["wired"]=Val{'u',string(1,1)};sim::nvs["ns0"]=Val{'S',"Venue"};sim::nvs["np0"]=Val{'S',"password1"};WiFi.air=sgn::WiFi.air={{"Venue","password1",-50},{"<b>&'\"","x",-70}};onAir={{IPAddress(192,168,1,50),true}};
 sim::us=(uint64_t)R(2)*(4294967296ull-200000)*1000;power();uint64_t end=sim::us+(uint64_t)(secs*1e6);
 sim::net=[&](const string&u,const string&){int k=R(4);return k==0?sim::Net{-1,""}:k==1?sim::Net{200,string(R(6000),'x')}:k==2?sim::Net{200,"{\"vs\":\"9.9.9\",\"fs\":\"x.bin\",\"ss\":150000,\"hs\":\""+string(64,'a')+"\",\"gs\":\""+lic86+"\"}"}:sim::Net{404,""};};
 while(sim::us<end&&!fs->dead&&!fm->dead){int a=R(100);if(!R(6))sim::sigOk=R(2);
  if(a<30){static const char*S[]={"info","status","help","flip on","flip off","test","test off","sn 0003","sn auto","sn !!","product nonce","product set BUILTIN AAAA","!!S INFO","!!M INFO","!!M CAL?","!!M CALSTATUS","!!S STOP","!!M STOP","!!S DATA 0 e9","!!M DATA 0 zz","!!M END","!!","!!S","!!X y"};string s=R(6)?S[R(24)]:val();if(!R(8))s=string("!!")+"SM"[R(2)]+" BEGIN 9.9.9 "+(R(3)?"150000":val())+" "+string(64,'a')+" "+lic86;usb(s,R(100)/100.);}
  else if(a<55){static const char*U[]={"/","/save","/api/info","/api/update","/nope"};static const char*K[]={"token","ssid","pass","pair","unpair","meter","flip","k","size","release","digest","approval"};sim::Req q;q.uri=U[R(5)];for(int n=R(6);n--;)q.args[K[R(12)]]=val();if(R(2))q.args["token"]=sgn::setupToken;if(R(2))q.args["k"]=sgn::updKey;if(R(2)){q.args["digest"]=string(64,'a');q.args["approval"]=lic86;q.args["release"]="9.9.9";}if(q.uri=="/save"&&R(30))q.args["token"]="x";q.method=R(2)?HTTP_POST:HTTP_GET;if(q.uri=="/api/update"){q.method=HTTP_POST;q.file=string(1+R(9000),(char)R(256));q.args["size"]=R(2)?std::to_string(q.file.size()):val();q.abortUpload=!R(3);}sgn::web.q.push_back(q);}
  else if(a<70){string s;int k=R(4);if(!k)for(int i=R(500);i--;)s+=(char)R(256);else{char b[230];if(k==1)snprintf(b,230,"%s:%08x:{\"now\":%s,\"amb\":%s,\"red\":%s,\"fault\":false}",productToken,R(9999),val().substr(0,20).c_str(),val().substr(0,20).c_str(),"98");else{string h;for(int i=R(100);i--;){char z[3];snprintf(z,3,"%02x",R(256));h+=z;}snprintf(b,230,"%s:W%08x%02x%.180s",productToken,R(~0u),R(40),h.c_str());}char f[260];snprintf(f,260,"@%s*%08lx\n",b,(unsigned long)esp_rom_crc32_le(0,(uint8_t*)b,strlen(b)));s=f;}for(char c:s)(R(2)?sgn::Serial1:Serial1).in.push_back(c);}
  else if(a<76)cableOn=R(4);else if(a<80)noise1=R(3)?0:50+R(500);else if(a<84)sim::levelDb=R(130);else if(a<87)sim::micDead=!R(3);else if(a<90){if(R(2))sgn::WiFi.conn=false;else sgn::WiFi.connAt=sim::us+1000;}else if(a<92)meterReachable=R(3);else if(a<96)press(R(3)?7:6,R(8)?R(150)/100.:.1);
  run(R(10)?R(300)/1000.:R(12));CHECK(sgn::bri>=0&&sgn::bri<4,"brightness");CHECK((unsigned)sgn::show<8,"state");}
 return 0; }
