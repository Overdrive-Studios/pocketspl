const {chromium}=require('playwright-core'),assert=require('node:assert/strict');
const html=require('fs').readFileSync(process.argv[2],'utf8');
(async()=>{
 const browser=await chromium.launch({channel:'chrome',headless:true});
 try{
 for(const width of [320,390,768]){
 const p=await browser.newPage({viewport:{width,height:780}});p.setDefaultTimeout(3400);
 const errs=[],sent=[];
 p.on('pageerror',e=>errs.push(e.message));
 p.on('console',msg=>{if(msg.type()==='warning' && /Error/.test(msg.text()))errs.push(msg.text().slice(0,100))});
 const n={mode:'ap',ap:true,ip:'192.168.4.1',ssid:'PocketSPL 0042',apname:'PocketSPL 0042',mdns:'pocketspl-0042',saved:[]};
 const st={model:'PS-1S',sn:'0042',lid:'12345',net:n,db:60,tc:true,lock:false,wired:true,w:0,r:0,signs:[],invites:[],amb:85,red:95};
 await p.route('**/*',r=>{
 const req=r.request(),url=new URL(req.url());
 if(req.isNavigationRequest())return r.fulfill({contentType:'text/html; charset=utf-8',body:html});
 if(url.pathname==='/api/scan')return r.fulfill({json:{nets:[{s:'test',r:-82,l:false},{s:'Venue & Hall',r:-30,l:true},{s:'test',r:-89,l:false}]}});
 if(url.pathname==='/api/join'||url.pathname==='/api/displaywifi'){
 sent.push(req.postData());assert(!url.search);
 if(url.pathname==='/api/join'){n.mode='joining';n.ssid='Venue & Hall'}else n.displayWaiting=true;
 return r.fulfill({json:st});
 }
 if(url.pathname==='/api/state')return r.fulfill({json:st});
 return r.abort();
 });
 const shot=async name=>{if(width===390&&process.argv[3])await p.screenshot({path:process.argv[3]+'/'+name+'.png'})};
 const check=async()=>assert(await p.locator('#psGuide').evaluate(d=>d.scrollWidth<=d.clientWidth+1));
 try{
 await p.goto('http://192.168.4.1/');await p.waitForSelector('#psFind');await check();await shot('welcome');
 await p.click('#psFind');await p.waitForSelector('#psList button');
 assert.equal(await p.locator('#psList button').count(),2);
 await p.click('#psManual');await p.click('#psBack');
 await p.locator('#psList button').first().click();await check();
 assert.equal(await p.inputValue('#psSSID'),'Venue & Hall');
 await p.fill('#psPassword','demo + 123');await shot('connect');await p.click('#psConnect');
 await p.waitForSelector('text=Joining Wi-Fi…');assert.equal(new URLSearchParams(sent[0]).get('display'),'1');
 assert.equal(await p.inputValue('#psPassword'),'');
 n.mode='ap';await p.waitForSelector('text=Let’s try again');
 await p.click('#psChange');await p.locator('#psList button').first().click();await p.fill('#psPassword','new pass');await p.click('#psConnect');
 await p.waitForSelector('text=Joining Wi-Fi…');
 Object.assign(n,{mode:'sta',ip:'192.168.1.22',displayStatus:'Waiting for display confirmation…',displayWaiting:true});
 await p.waitForSelector('#psAddress');assert(!await p.isVisible('#psDone'));
 n.displayWaiting=false;await p.click('#psRetry');assert.equal(sent[2],'sync=1');
 Object.assign(n,{displayWaiting:false,displayReady:true,displayStatus:'Display connected over WiFi'});
 await p.waitForSelector('#psDone');await check();assert.doesNotMatch(await p.locator('#psGuide').innerText(),/both|display|devices|meter|screen/i);await shot('ready');await p.click('#psDone');
 Object.assign(n,{mode:'ap',displayReady:false});await p.reload();await p.waitForSelector('#psStart');assert(!await p.isVisible('#psGuide'));
 await p.click('#psStart');await p.click('#psSkip');
 st.model='PS-1W';await p.waitForSelector('#psStart',{state:'hidden'});
 console.log(width,'setup, retry, handoff, offline and model checks passed',errs.slice(0,2));
 assert.equal(errs.length,0);
 }catch(e){console.log(errs.slice(0,3),await p.locator('#psGuide').innerText());throw e}
 await p.close();
 }
 }finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
