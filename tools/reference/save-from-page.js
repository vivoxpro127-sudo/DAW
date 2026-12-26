// Opens the owner's untouched original page in Chromium and presses its own Save files, with all four boxes ticked.
// Use: node save-from-page.js path/to/original/folder output-folder   (writes web.zip; then compare with subtract.py)
const pw=require('playwright'),http=require('http'),fs=require('fs'),path=require('path');const [,,root,out]=process.argv;
(async()=>{const T={'.html':'text/html','.js':'text/javascript','.json':'application/json','.flac':'audio/flac'};
const s=http.createServer((q,r)=>{let p=decodeURIComponent(q.url.split('?')[0]);if(p==='/')p='/index.html';if(q.method==='POST'){const f=fs.createWriteStream(path.join(out,'web.zip'));q.pipe(f);f.on('finish',()=>r.end('ok'));return}const f=path.join(root,p);if(!/^\/(index\.html|(app|engine|worker)\.js|songs\/[\w-]+\.(json|flac))$/.test(p)||!fs.existsSync(f)){r.statusCode=404;return r.end()}r.setHeader('content-type',T[path.extname(f)]);r.end(fs.readFileSync(f))}).listen(0);
await new Promise(k=>s.on('listening',k));const b=await pw.chromium.launch(),p=await b.newPage();console.log('Chromium',b.version());
p.on('pageerror',e=>console.log('page error',e.message));
await p.addInitScript(()=>{const d={save:async({filename,data})=>{window.__name=filename;await fetch('/upload',{method:'POST',body:data})}};window.claude=new Proxy({},{get:(t,k)=>k==='download'||k==='downloads'?d:k==='use'?async()=>d:undefined});});
await p.goto('http://localhost:'+s.address().port+'/');
await p.waitForFunction(()=>window.workbench?.song&&workbench.state.pending===0&&!workbench.state.loading&&workbench.state.built>0,null,{timeout:90000});
console.log(JSON.stringify(await p.evaluate(()=>({state:workbench.state,tracks:workbench.song.tracks.map(t=>[t.role,t.sound||'recording',t.vol,t.pump,t.space,t.bright,t.lufs,!!t.mute])}))));
await p.click('#save');await p.check('#smix');await p.check('#sparts');await p.check('#smid');await p.check('#ssong');await p.click('#sgo');
await p.waitForFunction(()=>/Saved|save|available/.test(document.getElementById('sstat').textContent)&&!document.getElementById('sgo').disabled,null,{timeout:90000});
console.log(await p.evaluate(()=>document.getElementById('sstat').textContent+' '+window.__name));await b.close();s.close()})().catch(e=>{console.error(e.message);process.exit(1)});
