// Exercise the compiled Software page with two simulated signs. No device access.
const fs = require('node:fs');
const assert = require('node:assert/strict');
const vm = require('node:vm');
const html = fs.readFileSync(process.argv[2]).toString('utf8');
const section = html.slice(html.indexOf('const SIGN_URL='),html.indexOf('/* ---- software updates ---- */'));
const compare = html.match(/function verCmp\(a,b\).*?\n/)[0];
const g = {sn:'SIGN-1234', v:'2.1.8', ip:'192.168.1.55', ago:0};
const other = {...g,sn:'SIGN-5678',ip:'192.168.1.56'};
const nodes = {};
function node(){return {style:{}, children:[],append(...a){this.children.push(...a)},setAttribute(){},appendChild(e){this.append(e)}};}
let sent=[],mode='';
const ctx = {
  st:{lid:'ABCD01234567',signs:[g,other]}, $:id=>nodes[id]??=node(), document:{createElement:node},
  URL, URLSearchParams,getPin:()=>"1234",confirm:()=>mode==="remove", AbortController, setTimeout, clearTimeout, pinQ:()=>'',fetchFirmware:async()=>({size:123}),
  FormData:class{append(){}},
  XMLHttpRequest:class{
    upload={};open(method,url){this.url=url;}send(){sent.push(this.url);this.responseText='{"ok":true}';this.onload();}
  },
  async fetch(url){
    if(/^https:\/\/raw\.githubusercontent\.com\/Overdrive-Studios\/pocketspl\/auto\/(ps1s\/)?auto\.json$/.test(url))   // every model: Workshop approval (standard or PS-1S channel)
      return {ok:true,json:async()=>({vs:'2.1.9',ss:123,hs:'a'.repeat(64),gs:'b'.repeat(86)})};
    if(url==='/api/removesign'){
      assert.equal(arguments[1].method,'POST');
      assert.equal(arguments[1].body.toString(),'sn=SIGN-1234&ip=192.168.1.55&pin=1234');
      return {ok:true,text:async()=>"Removed"};
    }
    if(url.startsWith('/api/signkey?')){
      assert(url.includes('&ip='+g.ip));
      return {json:async()=>mode==='expired'?{}:{k:'test'}};
    }
    assert.equal(url,'http://'+g.ip+'/api/info');
    return {json:async()=>({model:'PS-SIGN',serial:mode==='swapped'?other.sn:g.sn,v:mode==='changed'?'2.1.9':g.v})};
  }
};
vm.runInNewContext(compare+section+'\nsignInfo={version:"2.1.9",url:"file.bin",notes:"Current note"};renderSigns();',ctx);
assert.equal(nodes.pairId.textContent,ctx.st.lid);
assert.equal(nodes.signList.children[0].textContent,'Sign v2.1.9 — Current note');
(async()=>{
 for(mode of ['expired','swapped','changed']){
    await ctx.updateSign(g);
    assert.equal(sent.length,0);
    assert.match(nodes.signMsg.textContent,/confirm|checked in/);
 }
 mode='match';await ctx.updateSign(g);
 assert.deepEqual(sent,['http://'+g.ip+'/api/update?size=123&release=2.1.9&digest='+'a'.repeat(64)+'&approval='+'b'.repeat(86)+'&k=test']);
 await ctx.removeScreen(g);assert.equal(ctx.st.signs.length,2);
 mode='remove';await ctx.removeScreen(g);assert.deepEqual(ctx.st.signs,[other]);
 console.log('Cancel removal and remove only selected sign passed');
 console.log('Software page passed missing, reassigned, changed and matching sign simulations');
})().catch(e=>{console.error(e);process.exitCode=1});
