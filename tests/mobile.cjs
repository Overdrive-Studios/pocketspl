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
        await page.route('**/*', r => r.request().isNavigationRequest()
          ? r.fulfill({contentType:'text/html; charset=utf-8',body}) : r.abort());
        await page.goto('http://meter.invalid/');
        await page.evaluate(() => document.fonts.ready);
        const overflow = await page.evaluate(()=>document.documentElement.scrollWidth-innerWidth);
        console.log(width, await page.title(), overflow, errors);
        if (overflow>1 || errors.length) process.exitCode=1;
        await page.close();
      }
      await context.close();
    }
  } finally { await browser.close(); }
})().catch(e=>{console.error(e);process.exitCode=1});
