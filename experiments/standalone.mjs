// Bundle the verified read-only replay into one offline document.
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { createHash } from 'node:crypto';
import assert from 'node:assert/strict';

const read=path=>readFileSync(new URL(path,import.meta.url),'utf8').replace(/\r\n/g,'\n');
const css=read('lab.css');
const data=read('results/replay.js');
const app=read('lab.js');
const hash=body=>"'sha256-"+createHash('sha256').update(body).digest('base64')+"'";
assert.doesNotMatch(data+app,/<\/script/i);
assert.doesNotMatch(css,/<\/style/i);
const policy="default-src 'none'; style-src "+hash(css)+"; script-src "+hash(data)+" "+hash(app)+"; base-uri 'none'";
const html=read('index.html')
  .replace(/<meta http-equiv="Content-Security-Policy"[^>]+>/,()=>'<meta http-equiv="Content-Security-Policy" content="'+policy+'">')
  .replace('<link rel="stylesheet" href="lab.css">',()=>'<style>'+css+'</style>')
  .replace(/<script defer src="[^"]+"><\/script>\n/g,'')
  .replace('</body>',()=>'<script>'+data+'</script>\n<script>'+app+'</script>\n</body>');
assert.doesNotMatch(html,/<(?:link|script)\b[^>]*(?:href|src)=/);
mkdirSync(new URL('../output/',import.meta.url),{recursive:true});
writeFileSync(new URL('../output/实验回放.html',import.meta.url),html);
