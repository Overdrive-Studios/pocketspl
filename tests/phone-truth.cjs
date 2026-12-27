// node tests/phone-truth.cjs <built meter .bin>: the phone page never shows something that isn't so
const { chromium } = require('playwright-core'), fs = require('node:fs'), assert = require('node:assert/strict'), http = require('node:http');
(async () => {
  const bin = fs.readFileSync(process.argv[2]).toString('latin1');
  const body = [...bin.matchAll(/<!DOCTYPE html>[^\0]*<\/html>/g)].map(m => Buffer.from(m[0],'latin1').toString('utf8')).sort((a,b)=>b.length-a.length)[0];
  const st = {db:88.4,fast:88.4,peak:90,max:91,fseq:20,fr:Array(20).fill(88.4),leq:85,leqs:60,w:0,r:0,warm:false,over:false,clip:false,calst:0,cal:0,amber:85,red:95,bright:15,batt:80,chg:false,
    theme:0,fw:'2.1.13',model:'PS-1W',ota:true,wired:true,board:'8MB',sn:'PSPL-1',latest:'',lock:false,micfault:false,fs:true,logo:false,fcal:null,clk:true,clock:'Wed 9:00 pm',schon:true,sch:'',standby:false,
    tc:true,lid:'ABCDEF012345',plg:{sched:true},lim:{on:true,db:100,win:2,w:0,gap:8,st:0,ven:-1,vens:[],val:null},roll:[[1,1,1],[1,1,1],[1,1,1]],rollfull:[true,true,true],dose:1,ss:{on:true,secs:60,mode:0,wake:0},
    log:{mins:3,secs:200,marks:0,t0:0},net:{mode:'ap',ssid:'x',apname:'PocketSPL 1',mdns:'pocketspl-1',ip:'192.168.4.1',ap:true,saved:[]},signs:[],invites:[]};
  let stall = false, refuse = false, posted = '';
  const srv = http.createServer((q,r) => { const u = new URL(q.url,'http://x');
    if (u.pathname === '/') { r.setHeader('Content-Type','text/html; charset=utf-8'); return r.end(body); }
    if (u.pathname === '/api/state' || u.pathname === '/api/set') { if (u.searchParams.has('sch') && !refuse) st.sch = u.searchParams.get('sch'); if (u.searchParams.has('ssmode')) st.ss.mode = +u.searchParams.get('ssmode');
      const j = JSON.stringify(st); r.setHeader('Content-Type','application/json'); r.setHeader('Content-Length',Buffer.byteLength(j));
      if (stall) { r.write(j.slice(0,300)); return; }                       // half the reply, then the WiFi drops
      return r.end(j); }
    if (u.pathname === '/api/update') { posted = q.url; q.resume(); return q.on('end',()=>r.end('{"ok":false,"err":"test end"}')); }
    if (u.pathname === '/api/log.json') return r.end('{"first":0,"laeq":[930,935,940],"cur":null,"curSecs":0,"marks":[]}');
    if (u.pathname === '/api/logs') return r.end('{"fs":true,"cur":"","logs":[]}');
    r.statusCode = 404; r.end(''); }).listen(0);
  const base = 'http://127.0.0.1:' + srv.address().port;
  const exe = process.env.CHROME; const browser = await chromium.launch(exe?{executablePath:exe}:{channel:'chrome'});
  const bad = [], check = (name, ok, more='') => { console.log((ok?'ok    ':'WRONG ')+name+(ok?'':' '+more)); if (!ok) bad.push(name); };
  try {
    const page = await browser.newPage({viewport:{width:390,height:800}}); const errors=[]; page.on('pageerror',e=>errors.push(e.message)); page.on('dialog',d=>d.accept());
    const size = 200000, img = Buffer.alloc(size); img[0] = 0xE9;
    await page.route(u=>!u.href.startsWith(base), r => /auto\.json/.test(r.request().url())
      ? r.fulfill({json:{v:'2.1.14',s8:size,h8:'a'.repeat(64),g8:'A'.repeat(86)}}) : r.abort());
    await page.goto(base); await page.waitForFunction(()=>document.getElementById('conn').textContent==='Live',null,{timeout:8000});
    // always on: the third screen saver choice
    await page.evaluate(()=>{showTab('settings');openPage('display');}); const aod = page.locator('#segSsMode button[data-v="2"]');
    check('always on is offered', await aod.isVisible() && !(await page.locator('#ssAod').isVisible()));
    await aod.click(); await page.waitForFunction(()=>document.querySelector('#segSsMode button[data-v="2"]').classList.contains('on'),null,{timeout:4000});
    check('always on reaches the meter and shows as chosen', st.ss.mode===2 && await page.locator('#ssAod').isVisible());
    if (process.env.SHOT) { await aod.evaluate(e=>e.closest('.card').scrollIntoView()); await page.waitForTimeout(400); await page.screenshot({path:process.env.SHOT}); }
    await page.waitForFunction(()=>!document.getAnimations().some(a=>a.playState==='running'),null,{timeout:4000}).catch(()=>{});   // the page slides in
    check('the buttons fit the phone', await page.evaluate(()=>[...document.querySelectorAll('#segSsMode button')].every(b=>b.scrollWidth<=b.clientWidth+1) && document.documentElement.scrollWidth<=innerWidth));
    await page.evaluate(()=>closePage()); await page.waitForTimeout(300);
    check('the menu says so', (await page.evaluate(()=>document.body.innerText)).includes('Clean · always on'));
    // the schedule
    await page.evaluate(()=>{ schRows=[{d:5,date:0,on:1110,off:120,lim:255,name:cleanName('Café Übermäßig été')}]; schDirty=true; });
    check('event names always fit the meter (20 bytes)', await page.evaluate(()=>new TextEncoder().encode(schRows[0].name).length<=20));
    refuse = true; await page.evaluate(()=>document.getElementById('schSave').onclick());
    check('a schedule the meter refused is not called saved', !/^Schedule saved/.test(await page.textContent('#toast')), await page.textContent('#toast'));
    refuse = false; await page.evaluate(()=>{ schRows=[{d:5,date:0,on:1110,off:120,lim:255,name:'Friday band'}]; schDirty=true; return document.getElementById('schSave').onclick(); });
    check('a good schedule is saved', /^Schedule saved/.test(await page.textContent('#toast')), await page.textContent('#toast'));
    // the gig chart's amber follows the venue's setting (8 dB under 100 here: 93 dB is amber)
    const amber = await page.evaluate(async()=>{ showTab('gig'); await loadLog(); const c=document.getElementById('gigChart'), d=c.getContext('2d').getImageData(0,0,c.width,c.height).data, t=document.createElement('canvas').getContext('2d');
      const n=v=>{ t.fillStyle=cv(v); t.fillRect(0,0,1,1); const q=t.getImageData(0,0,1,1).data; let k=0; for(let i=0;i<d.length;i+=4) if(d[i+3]>200&&Math.abs(d[i]-q[0])+Math.abs(d[i+1]-q[1])+Math.abs(d[i+2]-q[2])<12) k++; return k; }; return [n('--amber'),n('--green')]; });
    check('gig chart turns amber where the limit alarm does', amber[0]>amber[1], amber.join('/'));
    // installing from a file
    await page.setInputFiles('#updFile',{name:'PocketSPL.ino.bin',mimeType:'application/octet-stream',buffer:img});
    await page.waitForFunction(()=>!upd.busy,null,{timeout:15000});
    check('"Install from a file" sends an approved file', /release=2\.1\.14/.test(posted), await page.evaluate(()=>upd.note));
    // half a reply
    await page.evaluate(()=>showTab('meter')); stall = true; await page.waitForTimeout(7500);
    check('a reading that stopped arriving is not shown as Live', await page.textContent('#conn')==='Not connected', await page.textContent('#conn'));
    stall = false; await page.waitForTimeout(3000);
    check('it comes back by itself', await page.textContent('#conn')==='Live');
    check('no page errors', !errors.length, errors.join('; '));
  } finally { await browser.close(); srv.closeAllConnections(); srv.close(); }
  if (bad.length) process.exitCode = 1;
})().catch(e=>{console.error(e);process.exitCode=1});
