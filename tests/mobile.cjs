// node tests/mobile.cjs <compiled meter .ino.bin> (playwright-core + Chrome)
const { chromium } = require('playwright-core');
const fs = require('node:fs');
const assert = require('node:assert/strict');
(async () => {
  const bin = fs.readFileSync(process.argv[2]).toString('latin1');
  const pages = [...bin.matchAll(/<!DOCTYPE html>[^\0]*<\/html>/g)]
    .map(m => Buffer.from(m[0], 'latin1').toString('utf8'));
  assert.equal(pages.length, 3);
  pages.push(fs.readFileSync('web/index.html','utf8'));
  const browser = await chromium.launch({channel:'chrome', headless:true});
  try {
    for (const width of [320,390,768]) {
      const context = await browser.newContext({viewport:{width,height:800},isMobile:true,hasTouch:true});
      for (const body of pages) {
        const page = await context.newPage();
        const errors = [];
        page.on('pageerror', e => errors.push(e.message));
        let live = {now:101.3, amb:94, red:98, fault:false, standby:false};
        await page.route('**/*', r => {
          const path = new URL(r.request().url()).pathname;
          if (r.request().isNavigationRequest())
            return r.fulfill({contentType:'text/html; charset=utf-8',body});
          if (path==='/api/live') return r.fulfill({json:live});
          if (path==='/api/meters') return r.fulfill({json:[{self:true,name:'Stage',ip:'192.168.4.1'}]});
          return r.abort();
        });
        await page.goto('http://meter.invalid/');
        await page.evaluate(() => document.fonts.ready);
        const title = await page.title();
        const stage = title === 'PocketSPL stage';
        if (stage || title === 'PocketSPL - all meters') {
          const value = page.locator(stage?'#v':'.t .v');
          const message = page.locator(stage?'#msg':'.t .st');
          const waitText = (node,text)=>node.filter({hasText:text}).waitFor({timeout:4000});
          await waitText(value,'101');
          assert(await page.locator(stage?'body.r':'.t.r').count());
          live = {...live,fault:true};
          await waitText(message,stage?'CHECK MIC':'Check the mic');
          assert((await value.textContent()).includes('--'));
          live = {...live,fault:false,standby:true};
          await waitText(message,/standby/i);
          live = {...live,standby:false,now:87};
          await waitText(value,'87');
        }
        const overflow = await page.evaluate(()=>document.documentElement.scrollWidth-innerWidth);
        console.log(width, await page.title(), overflow, errors);
        if (overflow>1 || errors.length) process.exitCode=1;
        await page.close();
      }
      await context.close();
    }
  } finally { await browser.close(); }
})().catch(e=>{console.error(e);process.exitCode=1});
