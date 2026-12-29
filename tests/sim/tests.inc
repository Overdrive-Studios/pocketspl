static LogRec* LR=logRec;
double leqRef(double db){return db;}
void phone(){get("/api/state");}
void tapBtn(double s){sim::pin[PIN_BTN]=1;runFor(s);sim::pin[PIN_BTN]=0;runFor(0.15);}
int screens(){ boot(); int n=0; system("mkdir -p shots; rm -f shots/*.ppm"); auto shot=[&](const char*name){runFor(0.4);char f[90];snprintf(f,90,"shots/%02d_%s.ppm",n++,name);ppm(f);};
 sim::levelDb=78; runFor(3); shot("fast"); sim::levelDb=101.6; runFor(3); shot("loud"); sim::levelDb=112; runFor(3); shot("vloud"); sim::levelDb=60;runFor(3);
 tapBtn(1.5); shot("resp_toast"); runFor(2); shot("slow"); tapBtn(1.5); runFor(3); shot("leq"); tapBtn(1.5); runFor(3); shot("gig_nolimit"); get("/api/set",{{"limOn","1"},{"limDb","100"},{"limWin","0"}}); sim::levelDb=98.5; get("/api/set",{{"newlog","1"}}); runFor(70); shot("gig_near"); sim::levelDb=108; runFor(60); shot("gig_over"); get("/api/set",{{"venSave","Front Bar Late"}}); runFor(4); shot("gig_venue");
 sim::battPct=9; sim::battV=3.6; runFor(3); shot("lowbatt"); runFor(0.5); shot("lowbatt2"); sim::battPct=100;sim::battV=4.1;sim::battRate=20; runFor(100); shot("charge100"); get("/api/set",{{"r","0"}}); sim::micDead=true; runFor(4); shot("micfault"); sim::micDead=false; runFor(5);
 tapBtn(0.1);tapBtn(0.1); shot("picker"); runFor(5); get("/api/set",{{"mark","Support band started ok"}}); shot("marker"); runFor(3); get("/api/set",{{"stgOn","1"}}); runFor(3); shot("stage"); sim::levelDb=101; runFor(302); shot("stage_done"); get("/api/set",{{"stgOn","0"},{"r","0"}}); runFor(3); serial("auth "+string(86,'A')); sim::sigOk=true; serial("nonce"); runFor(1); serial("auth "+string(86,'A')); runFor(1); serial("cal94"); runFor(3); shot("cal"); runFor(6); shot("cal_done"); runFor(3); serial("updating"); runFor(1); shot("usbupd"); runFor(62);
 drawUpdateScreen("Updating","Don't switch off",47,C_ACCENT); {char f[90];snprintf(f,90,"shots/%02d_update.ppm",n++);ppm(f);} drawUpdateScreen("Failed","Nothing was changed",-1,C_RED); {char f[90];snprintf(f,90,"shots/%02d_failed.ppm",n++);ppm(f);} clPowerOff("Battery","flat","Charge with USB-C");pushCanvas();{char f[90];snprintf(f,90,"shots/%02d_flat.ppm",n++);ppm(f);}
 lastFrameOk=false; wiredModel=true;standby=true;schN=1;schDay[0]=5;schOnM[0]=1110;schOffM[0]=120;plugOn[6]=true;schEnabled=true;setClockMs(1798027200000LL); standbyShowUntil=millis()+99999; clStandby(millis());pushCanvas();{char f[90];snprintf(f,90,"shots/%02d_standby.ppm",n++);ppm(f);} standby=false;schEnabled=false;
 get("/api/set",{{"theme","1"}}); runFor(4); for(int r:{0,1,2,4}){get("/api/set",{{"r",std::to_string(r)}});runFor(3);shot(("studio"+std::to_string(r)).c_str());} get("/api/set",{{"mark","Long marker text 12345"}});shot("studio_toast"); sim::micDead=true;runFor(4);shot("studio_fault");
 return 0; }

// what the log says against what was really played
struct Truth{double e=0;int n=0;};
int soak(){ // installed meter, 60 h, clock rolling over (49.7 days) in the middle, levels known for every minute
 sim::nvs["wired"]=Val{'u',string(1,1)}; sim::us=(4294967296ull-20ull*3600*1000)*1000; sim::epochAt=sim::us; sim::ntp=true; WiFi.air={{"Venue","password1",-50}}; sim::nvs["ns0"]=Val{'S',"Venue"};sim::nvs["np0"]=Val{'S',"password1"}; boot(); runFor(8);
 CHECK(WiFi.status()==WL_CONNECTED,"joined"); double t0=sim::us/1e6; uint32_t lastTot=logTotal; int kinds=0; double maxErr=0; int nights=0; uint32_t prev=logTotal;
 std::vector<double> want; int64_t secs0=logSecs; double cur=70; int seen=0;
 for(int h=0;h<60;h++){ int hod=(h+20)%24; bool show=hod>=20||hod<2; sim::levelDb=cur=show?88+R(12):45+R(8); runFor(120);   // settle over a minute edge
  uint32_t a=logTotal; if(a<prev)nights++; double before=cur; runFor(3600-120-60); int k=std::min<int>(logTotal,40); for(int i=1;i<k-1;i++){ const LogRec&r=logRec[(logTotal-i)%LOG_MAX]; if((uint32_t)i>=logTotal)break; double z=r.laeq/10.0; (void)z; seen++; maxErr=std::max(maxErr,fabs(r.lafmax/10.0-r.laeq/10.0)); double la=r.laeq/10.0-(r.lceq/10.0); (void)la; static double base=NAN; double off=r.laeq/10.0-before; if(std::isnan(base))base=off; if(fabs(off-base)>0.2){CHECK(false,"hour %d minute -%d logged %.1f for %.1f (usual %.2f)",h,i,z,before,base);break;} } prev=logTotal; runFor(60);
  CHECK(WiFi.status()==WL_CONNECTED&&!micFaulty(),"hour %d",h); }
 double el=sim::us/1e6-t0; printf("minutes checked %d, logs saved %zu, nights %d\n",seen,(size_t)[&]{uint32_t ids[40];return listLogs(ids,40);}(),nights);
 { uint32_t ids[40];int n=listLogs(ids,40);double mins=logTotal;for(int i=0;i<n;i++){LogFileHdr h;CHECK(readLogHdr(ids[i],h,false),"log %u",ids[i]);mins+=h.first+h.kept;LogFileHdr x=h;printf("  log %u: %u min, start %lld\n",ids[i],h.first+h.kept,(long long)x.t0);} CHECK(fabs(mins-el/60)<6,"logged %.0f of %.0f min",mins,el/60); }
 printf("setting writes in 60 h: %d, log bytes written: %ld KB\n",sim::nvsWrites,sim::fsWrites/1024); CHECK(sim::nvsWrites<200,"writes %d",sim::nvsWrites);
 return 0; }

int cut(int at){ // power lost at storage step <at>; next start must have everything up to the last minute or so
 string tf=stateFile+".t"; long total=-1; int marksWas=0; { std::ifstream f(tf); f>>total>>marksWas; } std::vector<string> logs; for(auto&f:sim::fs)if(f.first.rfind("/log",0)==0&&f.first.find(".bin")!=string::npos)logs.push_back(f.first);
 sim::us=5000000; boot();
 uint32_t ids[40];int n=listLogs(ids,40); for(int i=0;i<n;i++){LogFileHdr h;CHECK(readLogHdr(ids[i],h,true),"log %u broken after a power cut",ids[i]);} if(n<30)for(auto&l:logs)CHECK(sim::fs.count(l),"%s vanished",l.c_str());
 if(total>1){ long best=0; for(int i=0;i<std::min(n,2);i++){LogFileHdr h;if(readLogHdr(ids[i],h,false))best=std::max(best,(long)(h.first+h.kept));} CHECK(best>=total-1,"had %ld min, kept %ld",total,best); }
 CHECK(fabsf(calOffset-(sim::nvs.count("cal")?1.5f:0))<0.01,"calibration %f",calOffset);
 { std::ofstream f(tf); f<<-1<<" "<<0; } if(at<0){saveState();return 0;}
 serial("nonce"); sim::sigOk=true; runFor(.5); serial("auth "+string(86,'A')); serial("cal 1.5"); runFor(.5);
 sim::fsOps=0; long target=at; extern long gTot; 
 for(int s=0;s<900;s++){ { std::ofstream f(tf); f<<(newLogRequested||logTotal==0?-1:(long)logTotal)<<" "<<markCount; } if(s==200)get("/api/logname",{{"id","0"},{"name","My gig"}}); if(s==400)get("/api/set",{{"mark","m1"}}); if(s==620){ { std::ofstream f(tf); f<<-1<<" 0"; } sim::fsCutAt=target; get("/api/set",{{"newlog","1"}}); } sim::fsCutAt=target; runFor(1); }
 saveState(); return 0; }

int story(){ // a battery meter's evening, then an installed meter's
 string j; WiFi.stations=1; boot(); runFor(1); get("/api/set",{{"wifiauto","0"}});
 { sim::kind=1; sim::levelDb=94; j=get("/api/set",{{"cal94","1"}}); runFor(9); CHECK(calState==CAL_IDLE&&fabsf(calOffset)<0.05,"calibrator at 94 gives %.2f",calOffset); sim::levelDb=95.3; j=get("/api/set",{{"cal94","1"}}); runFor(9); CHECK(fabsf(calOffset+1.3)<0.05,"%.2f",calOffset); sim::levelDb=94;runFor(4);j=get("/api/state");CHECK(fabs(stod(field(j,"db"))-92.7)<0.11,"reads %s",field(j,"db").c_str()); sim::kind=0; float was=calOffset; sim::levelDb=88; j=get("/api/set",{{"cal94","1"}}); runFor(9); CHECK(calOffset==was,"loud room changed calibration to %.2f",calOffset); get("/api/set",{{"cal","0"}}); sim::kind=1; }
 for(double L:{40.,60.,85.,94.,110.,117.}){ sim::levelDb=L; get("/api/set",{{"reset","1"}}); runFor(4); get("/api/set",{{"reset","1"}}); runFor(6); j=get("/api/state"); CHECK(fabs(stod(field(j,"fast"))-L)<0.11&&fabs(stod(field(j,"leq"))-L)<0.11&&fabs(stod(field(j,"max"))-L)<0.11,"%.0f reads fast %s leq %s max %s",L,field(j,"fast").c_str(),field(j,"leq").c_str(),field(j,"max").c_str()); }
 // dose: 8 h at 85 is 100 %; an hour at 94 is 100 %
 sim::levelDb=94; get("/api/set",{{"newlog","1"}}); runFor(1800); j=get("/api/state"); CHECK(fabs(stod(field(j,"dose"))-50)<1.0,"half an hour at 94: dose %s",field(j,"dose").c_str()); CHECK(field(j,"mins")=="29"||field(j,"mins")=="30","mins %s",field(j,"mins").c_str());
 // limit alarm: 1 min average, limit 90
 get("/api/set",{{"limOn","1"},{"limDb","90"},{"limWin","0"},{"limW","0"},{"newlog","1"}}); sim::levelDb=80; runFor(65); j=get("/api/state"); CHECK(field(j,"st")=="0","below: %s",field(j,"st").c_str()); sim::levelDb=93; runFor(62); j=get("/api/state"); CHECK(field(j,"st")=="2"&&fabs(stod(field(j,"val"))-93)<0.2,"over: st %s val %s",field(j,"st").c_str(),field(j,"val").c_str()); sim::levelDb=88; runFor(62); j=get("/api/state"); CHECK(field(j,"st")=="1","near: %s",field(j,"st").c_str());
 // stage check
 get("/api/set",{{"stgOn","1"}}); sim::levelDb=97; runFor(2); get("/api/set",{{"r","2"}}); runFor(150); sim::levelDb=100; runFor(152); j=get("/api/state"); double wantLeq=10*log10((pow(10,9.7)+pow(10,10.0))/2); { size_t p=j.find("\"stg\""); string g=j.substr(p); CHECK(field(g,"done")=="true"&&fabs(stod(field(g,"a"))-wantLeq)<0.25,"stage %s want %.2f",field(g,"a").c_str(),wantLeq); } get("/api/set",{{"stgOn","0"},{"r","0"}});
 // spreadsheet and saved gigs
 get("/api/time",{{"t","1798027200000"},{"tz","600"},{"tzp","AEST-10"}}); get("/api/set",{{"newlog","1"}}); runFor(2); int64_t t0=clockNowMs(); sim::levelDb=91; runFor(125); get("/api/set",{{"mark","=Cut, \"loud\""}}); runFor(60); string csv=get("/api/log.csv"); CHECK(csv.find("91.0,91.0")!=string::npos,"csv %s",csv.c_str()); CHECK(csv.find("\"'=Cut, \"\"loud\"\"\"")!=string::npos,"marker quoting %s",csv.c_str()); { time_t t=(time_t)((t0+60000)/1000); setenv("TZ","AEST-10",1); tzset(); struct tm m; localtime_r(&t,&m); char b[30]; strftime(b,30,"%Y-%m-%d %H:%M",&m); CHECK(csv.find(b)!=string::npos,"time %s in %s",b,csv.c_str()); }
 // join a WiFi from the phone; wrong password; forget
 WiFi.air={{"Venue","password1",-50}}; get("/api/join",{{"ssid","Venue"},{"pass","nope12345"}}); runFor(60); CHECK(netMode==NET_AP&&apOn&&string(netMsg.c_str()).find("password was rejected")!=string::npos,"wrong password: mode %d %s",netMode,netMsg.c_str()); get("/api/join",{{"ssid","Venue"},{"pass","password1"}}); runFor(5); CHECK(netMode==NET_STA&&apOn&&netSsid[0]=="Venue","joined"); runFor(125); CHECK(!apOn,"own WiFi closes"); WiFi.conn=false; runFor(40); CHECK(apOn,"network lost: own WiFi back"); WiFi.connAt=sim::us+1; runFor(130); CHECK(!apOn&&netMode==NET_STA,"and closes again"); get("/api/net",{{"forget","0"}}); CHECK(!netSsid[0].length(),"forgotten"); wifiStop(); wifiStart(); runFor(2); CHECK(netMode==NET_AP&&apOn,"own WiFi");
 // saved gigs
 get("/api/set",{{"newlog","1"}}); runFor(1); { uint32_t ids[40]; int n=listLogs(ids,40); CHECK(n>=3,"saved %d",n); string id=std::to_string(ids[0]); get("/api/logname",{{"id",id},{"name","Big night"}}); j=get("/api/logs"); CHECK(j.find("Big night")!=string::npos,"name"); string c=get("/api/oldlog.csv",{{"id",id}}); CHECK(c.find("91.0,91.0")!=string::npos,"saved csv"); get("/api/logs",{{"del",id}}); CHECK(!sim::fs.count("/log"+id+".bin")&&!sim::fs.count("/log"+id+".nm"),"deleted"); }
 // PIN
 get("/api/set",{{"lockset","4321"}}); j=get("/api/set",{{"red","99"}}); CHECK(field(j,"denied")=="true"&&redFrom!=99,"lock"); j=get("/api/set",{{"red","99"},{"pin","4321"}}); CHECK(redFrom==99,"unlock %d",redFrom); for(int i=0;i<4;i++)get("/api/set",{{"red","70"},{"pin","0000"}}); j=get("/api/set",{{"red","70"},{"pin","4321"}}); CHECK(redFrom==99,"guess limit"); runFor(3); get("/api/set",{{"lockoff","1"},{"pin","4321"}}); CHECK(!lockPin.length(),"lock off");
 // screen saver, WiFi auto off, back with the button
 get("/api/set",{{"limOn","0"},{"wifiauto","10"}}); sim::levelDb=60; WiFi.stations=0; runFor(75); CHECK(!oled.on,"screen saver"); runFor(620); CHECK(!wifiOn,"WiFi off by itself"); tapBtn(0.2); CHECK(oled.on&&wMode==0,"wakes only"); tapBtn(1.3); CHECK(rMode==R_SLOW,"hold 1 s: r%d",rMode); CHECK(sim::nvs["wifi"].b[0]==1,"WiFi choice kept"); tapBtn(3.3); CHECK(wifiOn,"hold 3 s"); tapBtn(0.1); tapBtn(0.1); tapBtn(0.1); CHECK(wMode==1,"weighting w%d",wMode); runFor(4); CHECK(sim::nvs["w"].b[0]==1,"saved");
 // flat battery: log saved, then off
 sim::battPct=2; sim::battV=3.3; sim::battRate=-10; bool off=false; try{runFor(30);}catch(sim::Restart&r){off=!strcmp(r.why,"off");} CHECK(off,"flat battery switches off"); CHECK(sim::fs.count("/cur.bin"),"log kept");
 return 0; }

int again(){ // stage check: a tap starts the next 5 minutes, but only once this one is finished
 auto shot=[&](const char*n){system("mkdir -p shots");ppm(string("shots/again_")+n+".ppm");}; auto has=[&](const char*k){return get("/api/log.json").find(k)!=string::npos;};
 sim::kind=1; WiFi.stations=1; boot(); get("/api/set",{{"wifiauto","0"},{"ss","0"},{"stgOn","1"}}); sim::levelDb=90; runFor(6);
 for(int th=1;th>=0;th--){ get("/api/set",{{"theme",std::to_string(th)},{"reset","1"}}); runFor(100); int w=wMode; uint64_t n0=leqN; shot("running");
  tapBtn(.1); runFor(3); CHECK(leqN>n0&&!stageDone&&wMode==w,"a tap part way does nothing"); 
  uint32_t c0=stageCount; sim::levelDb=th?90:94; runFor(202); CHECK(stageDone&&stageCount==c0+1,"finished"); runFor(3); shot("done"); double r1=toDb(stageMsA);
  runFor(30); CHECK(stageDone&&fabs(toDb(stageMsA)-r1)<1e-6,"stays locked"); 
  sim::levelDb=101; runFor(2); tapBtn(.1); runFor(.4); shot("tapped"); CHECK(!stageDone&&leqN<FS*2,"one tap restarts: %llu",(unsigned long long)leqN); CHECK(wMode==w&&rMode==R_LEQ,"nothing else changes"); 
  char k[32]; snprintf(k,sizeof k,"Check %u A",(unsigned)stageCount); CHECK(has(k),"the finished one is in the log"); runFor(5); shot("new");
  tapBtn(.1); runFor(2); CHECK(leqN>FS*5,"a second tap doesn't restart it again");
  runFor(300); CHECK(stageDone&&stageCount==c0+2&&fabs(toDb(stageMsA)-101)<.3,"next check is its own: %.2f",toDb(stageMsA)); sim::levelDb=90; }
 // double-click on a finished check: starts one, opens nothing
 int w=wMode; tapBtn(.1); runFor(.15); tapBtn(.1); runFor(4); CHECK(!stageDone&&wMode==w&&stageOn,"double-click"); runFor(300); CHECK(stageDone,"done");
 // resting screen: the first press only wakes it
 get("/api/set",{{"ss","1"},{"ssmode","0"},{"sssecs","30"}}); runFor(40); CHECK(!oled.on,"screen off"); tapBtn(.1); runFor(1); CHECK(oled.on&&stageDone,"wakes, result still there"); tapBtn(.1); runFor(1); CHECK(!stageDone,"second press restarts");
 // tapped in the very instant it finishes: never loses the log entry
 get("/api/set",{{"ss","0"},{"reset","1"}}); uint32_t c=stageCount; for(int i=0;i<400&&stageCount==c;i++){ runFor(leqN>STAGE_SAMPLES-FS?.05:1); if(leqN>STAGE_SAMPLES-FS*2) tapBtn(.06);} runFor(3); { char k[32]; snprintf(k,sizeof k,"Check %u A",(unsigned)(c+1)); CHECK(stageCount==c+1&&has(k),"logged: %u",(unsigned)stageCount); }
 // held button still changes the mode; other screens still ignore a tap
 get("/api/set",{{"stgOn","0"},{"r","2"}}); runFor(310); uint64_t n=leqN; tapBtn(.1); runFor(3); CHECK(leqN>n,"plain LEQ isn't reset by a tap");
 return 0; }

int64_t wall(){return sim::realEpoch+(int64_t)(sim::us-sim::epochAt)/1000;}
void until(int d,int h,int m){ // Brisbane time, December 2026
 int64_t t=(1798027200LL-22*3600+(d-23)*86400LL+h*3600+m*60)*1000; while(wall()<t)runFor(20); }
int venue(){ std::vector<string> alerts; string autoj; bool filebad=false;
 auto put=[&](const char*k,const string&v){sim::nvs[k]=Val{'S',v};}; sim::nvs["wired"]=Val{'u',string(1,1)}; put("ns0","Venue");put("np0","password1");put("lic_sched",string(86,'A'));put("tzp","AEST-10");put("alTopic","t1"); sim::sigOk=true;sim::ntp=true; sim::nvs["autoUpd"]=Val{'u',string(1,1)};
 string fw(1,(char)0xE9); fw+=string(150000,'x')+"POCKETSPL-FW PS-1 9.9.9 .. POCKETSPL-FLASH 8MB;"+string(1000,'y'); char crc[9]; { uint32_t c=esp_rom_crc32_le(0,(uint8_t*)fw.data(),fw.size()); uint8_t b[4];memcpy(b,&c,4);snprintf(crc,9,"%02x%02x%02x%02x",b[0],b[1],b[2],b[3]); }
 sim::net=[&](const string&u,const string&p){ if(u.find("ntfy.sh")!=string::npos){alerts.push_back(p);return sim::Net{200,"ok"};} if(u.find("auto.json")!=string::npos)return autoj.empty()?sim::Net{404,""}:sim::Net{200,autoj}; if(u.find("fw.bin")!=string::npos)return sim::Net{200,filebad?fw.substr(0,90000)+string(fw.size()-90000,'q'):fw}; return sim::Net{-1,""}; };
 sim::levelDb=50; WiFi.air={}; sim::epochAt=0; sim::us=1000000; boot(); // Wed 23 Dec, 10 pm; the router isn't up yet after a power cut
 runFor(70); CHECK(netMode==NET_AP&&apOn,"own WiFi while the router is off: mode %d",netMode); WiFi.air={{"Venue","password1",-50}}; runFor(200); CHECK(netMode==NET_STA,"joined when the router came back: mode %d",netMode);
 runFor(3); CHECK(clockSet,"clock from the internet"); string j=get("/api/set",{{"sch","4,1110,120,95,Thu band;20261226,1200,60,0,Boxing Day"},{"schon","1"},{"limOn","1"},{"limDb","100"},{"limWin","0"},{"alon","1"},{"alhold","2"},{"alback","1"}}); runFor(3); CHECK(standby,"closed on Wednesday night"); CHECK(field(j,"sch").find("Boxing Day")!=string::npos,"%s",field(j,"sch").c_str());
 until(24,18,29); CHECK(standby,"still closed 6:29"); until(24,18,31); CHECK(!standby&&limDb==95&&limOn,"open at 6:30 with its limit: standby %d lim %d",(int)standby,limDb); CHECK(markCount==1&&!strcmp(marks[0].text,"Thu band"),"event in the log: %d %s",markCount,marks[0].text);
 sim::levelDb=90; runFor(600); CHECK(alerts.empty(),"no alert under"); sim::levelDb=102; runFor(400); CHECK(alerts.size()==1&&alerts[0].find("limit 95")!=string::npos,"%zu alerts %s",alerts.size(),alerts.size()?alerts[0].c_str():""); sim::levelDb=88; runFor(240); CHECK(alerts.size()==2,"back under: %zu",alerts.size());
 // a phone changes the limit during the event: kept afterwards
 WiFi.conn=false; runFor(20); sim::levelDb=89; WiFi.connAt=sim::us+1000; runFor(5); CHECK(netMode==NET_STA,"short dropout");
 until(25,1,59); CHECK(!standby,"open to 2"); sim::levelDb=45; until(25,2,1); CHECK(standby&&limDb==100,"closed at 2, normal limit back: %d",limDb); { uint32_t ids[40];int n=listLogs(ids,40);LogFileHdr h;CHECK(n>=1&&readLogHdr(ids[0],h,true)&&abs((int)(h.first+h.kept)-450)<=1,"night saved: %d logs, %u min",n,n?h.first+h.kept:0); CHECK(llabs(h.t0-1798101000000LL)<3000,"starts %lld",(long long)h.t0); }
 // woken from the phone while closed
 get("/api/set",{{"wake","30"}}); runFor(3); CHECK(!standby,"woken"); runFor(1830); CHECK(standby,"back to standby after 30 min");
 // an approved update: a damaged download changes nothing, a good one restarts, and only while closed
 autoj=string("{\"v\":\"9.9.9\",\"f8\":\"fw.bin\",\"s8\":")+std::to_string(fw.size())+",\"h8\":\""+crc+string(56,'0')+"\",\"g8\":\""+string(86,'A')+"\"}"; filebad=true; until(26,12,0); CHECK(autoLast.indexOf("not installed")>=0,"damaged file: %s",autoLast.c_str()); filebad=false; bool re=false; try{until(26,19,0);until(27,0,59);CHECK(!standby&&!limOn,"Boxing Day, no limit: standby %d",(int)standby);until(27,18,0);}catch(sim::Restart&){re=true;} CHECK(re&&autoLast.indexOf("Updated to v9.9.9")>=0,"update: %s",autoLast.c_str()); int64_t w=wall(); int hr=(int)((w/1000+36000)%86400/3600); int dy=(int)((w/1000+36000)/86400-20445); printf("installed on day %d hour %d\n",dy,hr);
 return 0; }

int extras(int life){ string j;
 if(life==1){ boot(); runFor(2); get("/api/set",{{"wifiauto","0"}});
  for(int i=0;i<9;i++)get("/api/set",{{"limDb",std::to_string(90+i)},{"limWin","1"},{"limAmb",std::to_string(85+i)}}),get("/api/set",{{"venSave","Room "+std::to_string(i)+" Caf\xC3\xA9"}}); CHECK(venCount==8,"8 venues at most: %d",venCount); get("/api/set",{{"venUse","2"},{"venName","Room 2 Caf\xC3\xA9"}}); CHECK(limDb==92&&limGap==5&&limOn,"venue used: %d %d",limDb,limGap); get("/api/set",{{"venUse","3"},{"venName","Other"}}); CHECK(venAct==2,"wrong name refused"); get("/api/set",{{"venDel","0"},{"venName","Room 0 Caf\xC3\xA9"}}); CHECK(venCount==7&&venAct==1,"deleted: %d active %d",venCount,venAct);
  for(int i=0;i<45;i++)get("/api/set",{{"mark","m"+std::to_string(i)}}); CHECK(markCount==MARK_MAX,"markers %d",markCount); j=get("/api/log.json");
  // logo: shown even with the screen asleep; damaged ones refused
  runFor(75); CHECK(!oled.on,"asleep"); int w=100,h=40; string lg="PLG1"; lg+=(char)w;lg+=(char)0;lg+=(char)h;lg+=(char)0; for(int i=0;i<w*h;i++){lg+=(char)0xE0;lg+=(char)0x07;} j=get("/api/logo",{},HTTP_POST,lg); CHECK(field(j,"ok")=="true","logo %s",j.c_str()); bool lit=false; for(int i=0;i<4;i++){ loop(); } CHECK(oled.on,"logo lights the screen"); CHECK(get("/api/logo.bin").size()==lg.size(),"logo back"); j=get("/api/logo",{},HTTP_POST,lg.substr(0,500)); CHECK(field(j,"ok")=="false"&&get("/api/logo.bin").size()==lg.size(),"half a logo refused, old one kept"); j=get("/api/logo",{},HTTP_POST,lg+string(40000,'x')); CHECK(field(j,"ok")=="false","too big");
  // a sign: invite, code, wrong code, paired, read, removed, refused
  auto inv=[&](const char*r){return get("/api/signinvite",{{"sn","SIGN-1"},{"ticket",string(32,'a')},{"result",r}},HTTP_POST);}; string lid=licenceId().s; CHECK(inv("")==lid,"invite"); j=get("/api/state"); CHECK(j.find("SIGN-1")!=string::npos,"shown"); string hd=invitations[0].handle.s; get("/api/pairscreen",{{"id",hd},{"code","111111"}},HTTP_POST); CHECK(inv("")==lid+":111111","code handed over"); inv("wrong"); CHECK(invitations[0].status=="wrong","wrong"); get("/api/pairscreen",{{"id",hd},{"code","222222"}},HTTP_POST); inv(""); inv("paired"); CHECK(invitations[0].status=="paired","paired"); std::map<string,string> lv={{"pair",lid},{"sign","SIGN-1"},{"v","2.1.17"},{"k","0123456789abcdef"},{"screen","1"}}; j=get("/api/signlive",lv); CHECK(server.last.code==200&&j.rfind("{\"pair\":\""+lid+"\",",0)==0,"%s",j.c_str()); lv["pair"]="000000000000"; get("/api/signlive",lv); CHECK(server.last.code==409,"other meter's sign"); lv["pair"]=lid; get("/api/removesign",{{"sn","SIGN-1"},{"ip","192.168.4.2"}},HTTP_POST); CHECK(server.last.code==200,"remove"); get("/api/signlive",lv); CHECK(server.last.code==410,"removed sign turned away");
  // storage full: the oldest saved gigs make room, the running one is always saved
  for(int i=0;i<30;i++){ LogFileHdr hh={LOG_MAGIC,0,1440,86400,0,0,0}; string f((char*)&hh,sizeof hh); f+=string(1440*sizeof(LogRec),0); sim::fs["/log"+std::to_string(100+i)+".bin"]=f; } sim::nvs["lseq"]=Val{'i',string("\x81\0\0\0",4)}; for(int i=0;i<1080;i++)sim::fs["/junk"]+=string(1000,'j'); runFor(130); CHECK(sim::fs.count("/cur.bin")&&sim::fsUsed()<=1507328,"saved when full: used %zu",sim::fsUsed()); CHECK(sim::fs.count("/log129.bin")&&!sim::fs.count("/log100.bin"),"oldest went first"); sim::fs.erase("/junk");
  // phone update: not approved, cut off, damaged, then right
  string fw(1,(char)0xE9); fw+=string(150000,'x')+"POCKETSPL-FW PS-1 9.9.9 .. POCKETSPL-FLASH 8MB;"+string(1000,'y'); uint32_t c=esp_rom_crc32_le(0,(uint8_t*)fw.data(),fw.size()); uint8_t b[4];memcpy(b,&c,4); char crc[9]; snprintf(crc,9,"%02x%02x%02x%02x",b[0],b[1],b[2],b[3]); std::map<string,string> a={{"size",std::to_string(fw.size())},{"ver","9.9.9"},{"release","9.9.9"},{"digest",string(crc)+string(56,'0')},{"approval",string(86,'A')}};
  sim::sigOk=false; j=get("/api/update",a,HTTP_POST,fw); CHECK(field(j,"ok")=="false","unsigned refused"); sim::sigOk=true; string bad1=fw; bad1[77777]^=1; j=get("/api/update",a,HTTP_POST,bad1); CHECK(field(j,"ok")=="false","damaged refused"); auto old=a; old["release"]="2.1.0"; j=get("/api/update",old,HTTP_POST,fw); CHECK(field(j,"ok")=="false","older refused"); { sim::Req r;r.uri="/api/update";r.method=HTTP_POST;r.args=a;r.file=fw;r.abortUpload=true;r.hdr["X-PSPL"]="1";server.q.push_back(r);runFor(1);CHECK(!updBusy&&!updOk,"cut off"); } runFor(80); CHECK(!oled.on,"asleep again"); j=get("/api/update",a,HTTP_POST,fw); CHECK(field(j,"ok")=="true"&&oled.on,"update %s screen %d",j.c_str(),oled.on); runFor(5); CHECK(false,"should have restarted"); return 0; }
 if(life==2){ sim::nvs["theme"]=Val{'u',string(1,1)}; sim::resetReason=ESP_RST_SW; boot(); runFor(2); CHECK(venCount==7&&venAct==1&&!strcmp(venues[1].name,"Room 2 Caf\xC3\xA9")&&venues[1].gap==5,"venues kept: %d %d %s",venCount,venAct,venues[1].name); CHECK(isRemoved("SIGN-1"),"removal kept"); CHECK(hasLogo(),"logo kept"); CHECK(sim::nvs["updBad"].b=="9.9.9","went back noted (the old version is running)"); get("/api/set",{{"mark","x"}}); tapBtn(.1);tapBtn(.1); runFor(5); sim::micDead=true; runFor(4); get("/api/set",{{"stgOn","1"}}); runFor(2); sim::micDead=false;
  // factory reset
  get("/api/set",{{"factory","1"}}); runFor(5); }
 if(life==3){ boot(); runFor(2); CHECK(!venCount&&!limOn&&theme==TH_CLEAN&&!lockPin.length()&&fabsf(calOffset)<0.01,"factory settings"); uint32_t ids[40]; CHECK(listLogs(ids,40)==0,"logs cleared"); }
 return 0; }
