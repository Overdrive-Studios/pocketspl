// Independent offline check of a historical auto branch snapshot, using Node crypto.
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const {execFileSync} = require('node:child_process');
const {readFileSync} = require('node:fs');
const ref = process.argv[2] || '942333dfb2c49fb6db9e506ac61932ae3c12f0e1';
const read = file => execFileSync('git',['show',ref+':'+(process.argv[3]==='ps1s'?'ps1s/':'')+file],{maxBuffer:4*1024*1024});
const meta = JSON.parse(read('auto.json'));
const integrated=process.argv[3]==='ps1s';
if(process.argv[2])assert(!['f4','s4','g4','h4'].some(k=>k in meta));
for(const id of (process.argv[2]?['8','s']:['8','4','s'])){
  const sign = id==='s';
  const sketch = sign?'PocketSPL-Sign':'PocketSPL';
  const src = readFileSync('firmware/'+sketch+'/'+sketch+'.ino','utf8');
  const keys = [...src.matchAll(/LIC_PUB2?\[65\] = \{([^}]+)\}/g)].map(match=>{
    const bytes = Buffer.from(match[1].split(',').map(Number));
    assert.equal(bytes.length,65);
    assert.equal(bytes[0],4);
    const key = crypto.createPublicKey({format:'jwk',key:{
      kty:'EC',crv:'P-256',x:bytes.subarray(1,33).toString('base64url'),
      y:bytes.subarray(33).toString('base64url')}});
    return {key,dsaEncoding:'ieee-p1363'};
  });
  assert.equal(keys.length,2);
  const image = read(meta['f'+id]);
  assert.equal(image.includes('PS1S-USB-'+(sign?'S':'M')+'/'),integrated);
  assert(image.includes('POCKETSPL-FW '+(sign?'SIGN '+meta.vs+';':'PS-1 '+meta.v+'\0')));
  const digest = crypto.createHash('sha256').update(image).digest('hex');
  assert.equal(image.length,meta['s'+id]);
  assert.equal(digest,meta['h'+id]);
  assert(image.includes(sign?'POCKETSPL-FW SIGN ':'POCKETSPL-FLASH '+id+'MB;'));
  if(!sign) assert(image.includes('POCKETSPL-FW PS-1 '));
  const prefix = sign?'PocketSPL|SIGN|'+meta.vs:'PocketSPL|FW|'+meta.v+'|'+id+'MB';
  const payload = prefix+'|'+image.length+'|'+digest;
  const sig = Buffer.from(meta['g'+id],'base64url');
  const verify = message => keys.some(key=>crypto.verify('sha256',Buffer.from(message),key,sig));
  assert(verify(payload));
  assert(!verify(payload.replace(digest,'0'.repeat(64))));
  if(!sign) assert(!verify(payload.replace(id+'MB',id==='4'?'8MB':'4MB')));
  sig[0]^=1;
  assert(!verify(payload));
  console.log(meta['f'+id], 'image, digest and signature passed, changed inputs rejected');
}
