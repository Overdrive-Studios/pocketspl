const {chromium}=require('playwright-core'),assert=require('node:assert/strict');
const html=require('fs').readFileSync(process.argv[2],'utf8');
(async()=>{
 const browser=await chromium.launch({channel:'chrome',headless:true});
 try{
 for(const width of [320,390,768]){
  const page=await browser.newPage({viewport:{width,height:800}});
  const errors=[];
  page.on('pageerror',e=>errors.push(e.message));
  await page.route('**/*',r=>r.request().isNavigationRequest()?r.fulfill({contentType:'text/html; charset=utf-8',body:html}):r.abort());
  await page.goto('http://meter.invalid/');
  const result=await page.evaluate(async()=>{
    const out=[],sent=[];
    st={model:'PS-1S',net:{mode:'sta',ssid:'A',displayStatus:'Display WiFi connected',returnWire:true,displayVersion:'2.1.13'}};
    render=renderNet;addReadings=()=>{};toast=()=>{};
    const old=window.fetch;
    window.fetch=async(url,opts)=>{
      if(!['/api/join','/api/displaywifi'].includes(url))return old(url,opts);
      sent.push([url,opts.method,opts.body]);return {ok:true,json:async()=>st};
    };
    renderNet();
    out.push($('displayNetwork').hidden,$('syncDisplay').disabled,$('displayStatus').textContent);
    await $('syncDisplay').onclick();
    for(const model of ['PS-1S','PS-1','PS-1W']){
      st.model=model;renderNet();out.push($('displayNetwork').hidden);
      $('ssid').value='Hall & +';$('pass').value='abc+& #123';
      await $('joinBtn').onclick();
    }
    return {out,sent};
  });
  assert.deepEqual(result.out,[false,false,'Display WiFi connected · v2.1.13 · Cable confirmed',false,true,true]);
  assert.equal(result.sent.length,4);
  assert.equal(result.sent[0][0],'/api/displaywifi');
  result.sent.forEach(([url,method,data],i)=>{
   assert.equal(method,'POST');
   const b=new URLSearchParams(data);
   if(!i)return assert.equal(b.get('sync'),'1');
   assert.equal(url,'/api/join');assert.equal(b.get('pass'),'abc+& #123');assert.equal(b.get('display'),i===1?'1':'0');
  });
  assert.deepEqual(errors,[]);await page.close();console.log(width,'display WiFi controls and POST requests passed');
 }
 }finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
