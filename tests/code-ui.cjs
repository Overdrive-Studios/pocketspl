const { chromium }=require('playwright-core');
const fs=require('node:fs'), assert=require('node:assert/strict');
const html=fs.readFileSync(process.argv[2]).toString('utf8');
const app=html.slice(html.indexOf('let inviteKey='),html.indexOf('function renderSigns()'));
const fragment=html.slice(html.indexOf('<h2>Stage signs'),html.indexOf('<div id="signList"'));
(async()=>{
 const browser=await chromium.launch({channel:'chrome',headless:true});
 try{
  for(const width of [320,390,768]){
    const page=await browser.newPage({viewport:{width,height:800}});
    await page.setContent(fragment);
    await page.addScriptTag({content:`
      const $=id=>document.getElementById(id),getPin=()=>"";
      let st={net:{apname:'Stage 1'},invites:[{id:'a',sn:'SIGN-1',state:'ready'},{id:'b',sn:'SIGN-2',state:'ready'}]};
      window.fetch=async(url,opts)=>{window.sent=[url,opts.method,opts.body.toString()];return {ok:true,text:async()=>"Checking"}};
      ${app}
      renderInvites();
    `});
    const input=page.locator('#inviteList input').nth(1);
    await input.fill('019820');
    await page.evaluate(()=>{st.invites[0].state='wrong';renderInvites()});
    assert.equal(await input.inputValue(),'019820');
    await page.locator('#inviteList button').nth(1).click();
    assert.deepEqual(await page.evaluate(()=>window.sent),['/api/pairscreen','POST','id=b&code=019820&pin=']);
    await page.evaluate(()=>{st.invites[1].state='paired';renderInvites()});
    assert.match(await page.locator('#inviteList').innerText(),/Paired to this meter/);
    await page.evaluate(()=>{st.invites=[];renderInvites()});
    assert.equal(await page.locator('#inviteList form').count(),0);
    console.log(width,'two signs, leading zero, input retained, correct target, confirmation, expiry passed');
    await page.close();
  }
 }finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
