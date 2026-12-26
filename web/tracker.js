'use strict';
const $=s=>document.getElementById(s), hex=n=>n.toString(16).toUpperCase().padStart(2,'0');
const note=n=>['C-','C#','D-','D#','E-','F-','F#','G-','G#','A-','A#','B-'][n%12]+(Math.floor(n/12)-1);
const names=['Kick','Snare','Hat','Clap','FM Bass','Glass','Pulse','Air','Reed','Bell','Pluck','Pad'];
const MIDI=8,TRACKS=4+MIDI;
let activeRows=32,noteSkip=1;
const seq=(length=32)=>Array.from({length},()=>Array(TRACKS).fill(null));
let block=seq(), row=0,col=0,s=0,m=4, playing=false, timer,deadline, audio,port,access;
let channels=[1,2,3,4,5,6,7,8],gates=[2,3,1,6,2,3,1,6],samples=[],bpm=116;
let instruments=[1,2,3,4],pads=[false,false,false,false],loadInto=null;
const padKeys='zsxdcvgbhnjmq2w3',two=x=>String(x).padStart(2,'0');
const slotOf=(a,i)=>typeof a?.[3]==='number'?a[3]-1:i;
const sampleCell=(i,n,v,id)=>i<4&&id!==i?[n,v,0,id+1]:[n,v];
const bankBytes=bank=>bank.reduce((sum,a)=>sum+(a?.d.length||0),0);
let roles=Array(MIDI).fill('synth');
const isKit=i=>i>=4&&roles[i-4]==='drums';
const disabled=i=>i>=4&&roles[i-4]==='off';
const title=i=>i<4?samples[instruments[i]-1].name:disabled(i)?'Off':isKit(i)?'Drums':names[i];
const keyBase=i=>isKit(i)?36:48;
const previewKit=[0,1,2,3].map(kit);
const mute=Array(TRACKS).fill(false),solo=Array(TRACKS).fill(false),voices=Array.from({length:TRACKS},()=>new Set()),undo=[];
const allowed=i=>!disabled(i)&&!mute[i]&&(!solo.some((v,j)=>v&&!disabled(j))||solo[i]), ms=()=>15000/bpm;
const hint=t=>$('hint').textContent=t;
const clamp=(v,l,h)=>Math.max(l,Math.min(h,Math.round(Number(v)||l)));
function draft(){
 for(let r=0;r<32;r++){
  if([0,7,10].includes(r%16))block[r][0]=[48,113];
  if(r%8===4)block[r][1]=[48,97];
  if(r%2===0)block[r][2]=[r%4?50:48,r%4?76:46];
  if([12,27,30].includes(r))block[r][3]=[48,68];
 }
 for(const [i,pairs] of [[4,[[0,38],[3,38],[6,41],[10,36],[14,33],[16,34],[19,34],[22,36],[26,33],[29,36]]],
 [5,[[2,65],[8,69],[13,62],[18,60],[24,64],[28,57]]],
 [6,[[5,57],[9,60],[15,64],[21,53],[25,57],[31,55]]],
 [7,[[0,53],[8,52],[16,50],[24,55]]]])for(const [r,n]of pairs)block[r][i]=[n, i===4?94:63];
}
function kit(i){
 const hz=16574,len=[.38,.26,.092,.23][i],d=new Int8Array(Math.round(hz*len));
 let prev=0,seed=10+i;
 for(let j=0;j<d.length;j++){
  const t=j/hz;seed=seed*16807%2147483647;
  const noise=seed/1073741824-1;
  let y=[Math.sin(2*Math.PI*(49*t+2.55*(1-Math.exp(-48*t))))*Math.exp(-12*t),
   (.63*noise+.34*Math.sin(1150*t))*Math.exp(-15*t),
   .55*(noise-prev)*Math.exp(-48*t),
   .56*(noise-prev)*Math.exp(-21*t)*(t<.046&&t%.014>.006?.05:1)][i];
  prev=noise;d[j]=Math.round(121*y)
 }
 return {name:names[i],hz,d}
}
function displaySample(){
 const a=samples[instruments[s]-1],cv=$('scope'),c=cv.getContext('2d'),w=cv.width,h=cv.height;
 $('slot').textContent='S'+(s+1)+' / '+two(instruments[s]);$('sampleName').textContent=pads[s]?a.cuts+' pads from Z':a.name.slice(0,16);
 $('format').textContent='8-bit mono · '+a.hz+' Hz · '+Math.round(a.d.length/a.hz*1000)+' ms';
 c.clearRect(0,0,w,h);c.fillStyle='#1f4051';
 for(let i=0;i<w;i+=50)c.fillRect(i,0,1,h);
 for(let i=2;i<h;i+=20)c.fillRect(0,i,w,1);
 c.fillStyle='#70efcd';
 for(let x=0;x<w;x+=2){
  let lo=127,hi=-128;
  for(let j=Math.floor(x*a.d.length/w);j<(x+2)*a.d.length/w;j++){lo=Math.min(lo,a.d[j]);hi=Math.max(hi,a.d[j])}
  c.fillRect(x,h/2-hi*.59,2,Math.max(1,(hi-lo)*.59))
 }
 c.fillStyle='#f9b852';c.fillRect(0,0,4,h);c.fillRect(w-4,0,4,h)
}
function displayMidi(){
 $('lane').textContent='M'+(m-3);$('fmName').textContent=title(m);
 $('role').value=roles[m-4];
 for(const k of $('keyboard').children){
  const n=keyBase(m)+Number(k.id.slice(3))-48;
  k.title=k.ariaLabel=note(n)+' · MIDI '+n;k.disabled=disabled(m)
 }
 $('channel').value=channels[m-4];$('gate').value=gates[m-4];
 $('ch').innerHTML='<small>MIDI CH</small>'+String(channels[m-4]).padStart(2,'0');
 $('freeze').disabled=!!port||isKit(m)||disabled(m);$('freeze').style.opacity=$('freeze').disabled?'.45':'1';
 $('mode').textContent=disabled(m)?'Track off':port?'External MIDI':isKit(m)?'Local kit · 36–59':'Local FM sketch';
 $('connect').textContent=port?'● FM-1 · MIDI OUT':'● FM-1 · Preview'
}
function midiMsg(target,bytes){try{target.send(bytes)}catch{hint('MIDI output lost. Select Preview to restore local sound.')}}
const notesOf=a=>a?[a,...(Array.isArray(a[3])?a[3]:[])]:[];
function chord(a,n,v){
 const pitches=notesOf(a).map(q=>[q[0],q[1],q[2]||0]);
 const index=pitches.findIndex(q=>q[0]===n);
 if(index<0&&pitches.length===4){hint('Four notes fit in one MIDI cell.');return null}
 pitches[index<0?pitches.length:index]=[n,v,0];
 return [...pitches[0],pitches.slice(1)]
}
function off(i){for(const v of voices[i])releaseVoice(i,v)}
function releaseVoice(i,v){
 if(!voices[i].delete(v))return;
 if(v.key)finishHold(v.key);
 clearTimeout(v.t);
 if(v.port)midiMsg(v.port,[0x80+v.ch,v.n,0]);
 if(v.src){const now=audio.currentTime;v.g.gain.setTargetAtTime(0,now,.003);v.src.stop(now+.018)}
 if(i>=4)$('key'+(48+((v.n-keyBase(i))%24+24)%24))?.classList.remove('hit');
 if(!voices[i].size)$('meter'+i).style.width='0%'
}
function silence(){for(let i=0;i<TRACKS;i++)off(i)}
function startAudio(){
 if(!audio)audio=new AudioContext();
 if(audio.state==='suspended')audio.resume()
}
function sound(i,n,vel,duration,id=instruments[i]-1,previewSample=null){
 if(disabled(i))return;
 if(i<4)off(i);
 for(const old of voices[i])if(old.n===n)releaseVoice(i,old);
 if(voices[i].size>=4){
  const first=[...voices[i]].find(u=>!u.key);
  if(!first)return;
  releaseVoice(i,first)
 }
 const v={n};voices[i].add(v);$('meter'+i).style.width=(vel/1.27)+'%';
 if(i>=4){
  $('last').textContent='CH '+channels[i-4]+' · '+note(n);
  $('key'+(48+((n-keyBase(i))%24+24)%24))?.classList.add('hit')
 }
 if(i>=4&&port){
  v.port=port;v.ch=channels[i-4]-1;
  // A repeated pitch on the same physical channel must release its previous owner.
  voices.forEach((lane,j)=>{for(const prev of lane)if(j!==i&&prev.port===port&&prev.ch===v.ch&&prev.n===n)releaseVoice(j,prev)});
  midiMsg(port,[0x90+v.ch,n,vel])
 }else{
  const src=v.src=audio.createBufferSource(),g=v.g=audio.createGain();
  if(i<4||isKit(i)){
   const kitIndex=({35:0,36:0,38:1,39:3,40:1,42:2,44:2,46:2})[n]??(n%4);
   const a=previewSample||(i<4?samples[id]:previewKit[kitIndex]);if(!a.buffer){
    a.buffer=audio.createBuffer(1,a.d.length,22050);
    const arr=a.buffer.getChannelData(0);for(let j=0;j<arr.length;j++)arr[j]=a.d[j]/128
   }
   src.buffer=a.buffer;src.playbackRate.value=a.hz/22050*(i<4?2**((n-48)/12):1);
   duration=1000*a.d.length/22050/src.playbackRate.value
  }else{
   const hz=24000,f=440*2**((n-69)/12),len=Math.min(duration/1000,[4,2.8,1,11][(i-4)%4]);
   src.buffer=audio.createBuffer(1,Math.ceil(len*hz),hz);
   renderFM(src.buffer.getChannelData(0),i,f,hz,len)
  }
  g.gain.value=(i<4?.27:.22)*vel/127;src.connect(g).connect(audio.destination);src.start()
 }
 v.t=setTimeout(()=>releaseVoice(i,v),Math.max(10,duration));return v
}
let recording=false,takeStarted=false;
const held=new Map(), skip=Array(TRACKS).fill(null);
function checkpoint(){
 undo.push({selected,notes:patterns.map(p=>p.data.map(line=>line.slice()))});
 if(undo.length>80)undo.shift()
}
function finishHold(code){
 const h=held.get(code);if(!h)return;
 held.delete(code);
 const part=h.cell&&notesOf(h.target[h.r][h.i]).find(q=>q[0]===h.voice.n);
 if(part){
  part[2]=clamp((performance.now()-h.started)/h.period,1,128);
  if(block===h.target)paint(h.r,h.i)
 }
}
function release(code){
 const h=held.get(code);if(!h)return;
 finishHold(code);
 releaseVoice(h.i,h.voice)
}
function releaseAll(){for(const key of [...held.keys()])release(key)}
function recStatus(){
 $('record').classList.toggle('on',recording);
 $('record').setAttribute('aria-pressed',String(recording));
 $('record').textContent=recording?'● REC '+(col<4?'S'+(col+1):'M'+(col-3)):'● Record';
 document.querySelector('main').classList.toggle('recording',recording)
}
function endTake(){
 releaseAll();
 if(!recording)return;
 recording=false;recStatus();hint(takeStarted?'Take complete • Undo removes the take • Save project exports it.':'Recording ended • No notes entered.')
}
function toggleRecord(){
 if(recording){endTake();return}
 if(disabled(col)){hint('Choose an active track before recording.');return}
 releaseAll();takeStarted=false;recording=true;
 if(!playing)play();
 recStatus();hint('Recording • Play Z–M or Q–U • Notes snap to the nearest row • Record again to finish the take')
}
function liveNote(code,n,v,id=instruments[col]-1){
 if(disabled(col)){hint('Track off • Choose a synth, drum or sample track.');return}
 const i=col,period=ms(),started=performance.now(),sustain=i>=4;
 if(sustain&&[...voices[i]].filter(v=>v.key&&v.n!==n).length>=4){hint('Release a key first.');return}
 for(const v of voices[i])if(v.n===n)releaseVoice(i,v);
 let cell=null,r=row,target=block;
 if(recording){
  if(!takeStarted){checkpoint();takeStarted=true}
  const next=row===activeRows-1?following():null;
  const early=deadline-started<period/2&&(row!==activeRows-1||!!next);
  if(early&&next)target=patterns[next.pattern].data;
  r=early?(row+1)%activeRows:row;
  cell=sustain?chord(target[r][i],n,v):sampleCell(i,n,v,id);if(!cell)return;target[r][i]=cell;if(target===block)paint(r,i);
  // A slightly early key already sounded, so do not trigger it again on the next tick.
  if(early){
   if(skip[i]?.target!==target||skip[i].row!==r)skip[i]={target,row:r,notes:new Set()};
   skip[i].notes.add(n)
  }
  hint('Recorded '+note(n)+' on '+(i<4?'S'+(i+1):'M'+(i-3))+' • Row '+hex(r)+(allowed(i)?'':' • Track muted'))
 }
 if(!allowed(i))return;
 const voice=sound(i,n,v,sustain?128*period:period,id);
 if(sustain&&voice){
  voice.key=code;
  held.set(code,{i,r,started,period,cell,voice,target})
 }
}
function playCell(a,i,preview=false){
 if(!a||!allowed(i))return;
 const early=!preview&&skip[i]?.target===block&&skip[i].row===row;
 if(!a[3]&&!early)for(const v of voices[i])if(!v.key)releaseVoice(i,v);
 for(const [n,v,d] of notesOf(a)){
  if((early&&skip[i].notes.has(n))||[...voices[i]].some(u=>u.key&&u.n===n))continue;
  sound(i,n,v,preview?280:i>=4?ms()*(d||gates[i-4])*.93:0,slotOf(a,i))
 }
}
function runRow(){
 block[row].forEach((a,i)=>playCell(a,i));skip.fill(null)
}
function tick(){
 if(!playing||!advance())return;runRow();updateRow(true);
 deadline+=ms();if(deadline<performance.now())deadline=performance.now()+ms();
 timer=setTimeout(tick,deadline-performance.now())
}
function pause(){
 stopTest();endTake();playing=false;clearTimeout(timer);skip.fill(null);silence();$('play').textContent='▶ Play';$('play').classList.remove('on')
}
function play(){
 if(playing)return pause();
 unmark();startAudio();playing=true;$('play').textContent='Ⅱ Pause';$('play').classList.add('on');
 runRow();deadline=performance.now()+ms();timer=setTimeout(tick,ms());updateRow(true)
}
function edit(r,i,a){
 if(recording)endTake();checkpoint();
 block[r][i]=a;paint(r,i)
}
function paint(r,i){
 const cell=$('x'+r+'_'+i),a=block[r][i];
 cell.classList.toggle('pop',!!a);
 cell.title=notesOf(a).map(q=>note(q[0])+' · velocity '+q[1]+(i>=4?' · '+(q[2]||gates[i-4])+' rows':'')).join(' / ');
 cell.innerHTML=a?note(a[0])+' <b>'+(i<4?two(slotOf(a,i)+1):a[3]?.length?'+'+a[3].length:hex(i+1))+'</b> '+hex(a[1]):'··· ·· ··'
}
function full(){
 for(let r=0;r<128;r++){
  $('r'+r).style.display=r<activeRows?'':'none';
  if(r<activeRows)for(let i=0;i<TRACKS;i++)paint(r,i)
 }
}
function updateRow(scroll){
 document.querySelector('.row.hot')?.classList.remove('hot');$('r'+row).classList.add('hot');
 document.querySelector('.cell.active')?.classList.remove('active');$('x'+row+'_'+col).classList.add('active');
 $('pos').textContent=hex(row)+' / '+hex(activeRows-1);$('cursor').textContent='ROW '+hex(row)+'  /  '+(col<4?'S'+(col+1):'M'+(col-3))+' · '+title(col);
 if(!playing&&block[row][col])$('vel').value=block[row][col][1];
 if(scroll){const el=$('grid');el.scrollTop=row*23-el.clientHeight*.38}
}
function refresh(){
 for(let i=0;i<TRACKS;i++){
  const strip=$('strip'+i);
  strip.classList.toggle('sel',i===col);strip.classList.toggle('muted',!allowed(i));
  $('mute'+i).classList.toggle('on',mute[i]);$('solo'+i).classList.toggle('on',solo[i]);
  $('text'+i).textContent=title(i);
  if(i>=4)$('route'+i).value=channels[i-4];
  document.querySelectorAll('.c'+i).forEach(el=>el.classList.toggle('dim',!allowed(i)));
  if(!allowed(i))off(i)
 }
 $('muteAll').classList.toggle('on',mute.slice(4).every(Boolean));$('muteSamples').classList.toggle('on',mute.slice(0,4).every(Boolean))
}
function select(r,i,scroll=false){
 unmark();
 row=(r+activeRows)%activeRows;col=(i+TRACKS)%TRACKS;
 if(col<4){s=col;displaySample()}else{m=col;displayMidi()}
 updateRow(scroll);refresh();recStatus();
 const strip=$('strip'+col),wrap=document.querySelector('.wrap');
 const left=strip.getBoundingClientRect().left-wrap.getBoundingClientRect().left;
 if(left<0)wrap.scrollLeft+=left;
 else if(left+strip.offsetWidth>wrap.clientWidth)wrap.scrollLeft+=left+strip.offsetWidth-wrap.clientWidth
}
function makeUI(){
 for(let i=1;i<=16;i++)$('channel').add(new Option(i,i));
 $('strips').innerHTML='<div style="align-self:center;text-align:center">#</div>';
 for(let i=0;i<TRACKS;i++){
  const el=document.createElement('div');el.className='strip'+(i>=4?' ext':'');el.id='strip'+i;
  const id=i<4?'S'+(i+1):'M'+(i-3);
  const channel=i<4?'<small>PCM</small>':'<select aria-label="'+id+' MIDI channel" id="route'+i+'"></select>';
  el.innerHTML='<button class="name" id="name'+i+'"><span>'+id+'</span><b id="text'+i+'"></b></button><div class="flex">'+channel+'<button title="Mute" id="mute'+i+'">M</button><button title="Solo" id="solo'+i+'">S</button></div><div class="meter"><b id="meter'+i+'"></b></div>';
  $('strips').append(el);
  if(i>=4){
   const menu=$('route'+i);
   for(let ch=1;ch<=16;ch++)menu.add(new Option('CH'+ch+' ▾',ch));
   menu.onchange=()=>setChannel(i,+menu.value)
  }
  $('name'+i).onclick=()=>select(row,i);
  $('mute'+i).onclick=()=>{mute[i]=!mute[i];refresh()};
  $('solo'+i).onclick=()=>{solo[i]=!solo[i];refresh()}
 }
 for(let r=0;r<128;r++){
  const el=document.createElement('div');el.className='row'+(r%4===0?' beat':'');el.id='r'+r;
  el.innerHTML='<button class="num">'+hex(r)+'</button>';el.firstChild.onmousedown=e=>beginDrag(e,r,0,true);el.firstChild.onmouseenter=()=>extendDrag(r,0);
  for(let i=0;i<TRACKS;i++){
   const b=document.createElement('button');b.id='x'+r+'_'+i;b.tabIndex=-1;b.className='cell c'+i+(i>=4?' ext':'');
   b.onmousedown=e=>beginDrag(e,r,i,false);b.onmouseenter=()=>extendDrag(r,i);
   b.onclick=e=>{if(!e.detail){select(playing?row:r,i);if(!playing&&block[r][i]){startAudio();playCell(block[r][i],i,true)}}};
   el.append(b)
  }
  $('grid').append(el)
 }
 let white=0;
 for(let n=48;n<72;n++){
  const k=document.createElement('button');k.id='key'+n;k.title=note(n);k.ariaLabel=note(n);
  if([1,3,6,8,10].includes(n%12)){k.className='black';k.style.left=(white/14*100-2.35)+'%'}else white++;
  k.onclick=()=>{startAudio();sound(m,keyBase(m)+n-48,clamp($('vel').value,1,127),400)};$('keyboard').append(k)
 }
}
function init(){
 samples=[0,1,2,3].map(kit);draft();makeUI();full();displayMidi();select(0,0)
}
let region=null,drag=null,clip=null;
init();
new ResizeObserver(()=>document.documentElement.style.setProperty('--scrollbar',($('grid').offsetWidth-$('grid').clientWidth)+'px')).observe($('grid'));
$('record').onclick=toggleRecord;
$('play').onclick=play;$('stop').onclick=()=>cue(songMode,songMode?0:selected);
$('step').onclick=()=>{pause();startAudio();runRow();if(advance())select(row,col,true)};
$('panic').onclick=()=>{pause();hint('Stopped. Released all tracker notes.')};
$('tempo').onchange=()=>bpm=$('tempo').value=clamp($('tempo').value,40,240);
$('vel').onchange=()=>{
 const v=clamp($('vel').value,1,127);$('vel').value=v;const a=block[row][col];if(a&&!playing)edit(row,col,[a[0],v,...a.slice(2)])
};
$('role').onchange=()=>{
 off(m);roles[m-4]=$('role').value;displayMidi();refresh();updateRow(false);
 hint(disabled(m)?'This track is silent. Its notes are preserved.':'Keyboard starts at MIDI '+keyBase(m)+'. Existing notes and device patches stay unchanged.')
};
function setChannel(i,ch){
 off(i);channels[i-4]=ch;select(row,i);
 hint('M'+(i-3)+' → MIDI channel '+ch+' • Other tracks unchanged.')
}
$('channel').onchange=()=>setChannel(m,+$('channel').value);
document.querySelectorAll('main select, main input[type=number]').forEach(el=>el.addEventListener('change',()=>el.blur()));
$('gate').onchange=()=>gates[m-4]=+$('gate').value;
$('audition').onclick=()=>{startAudio();sound(s,48,105,0)};
$('erase').onclick=()=>{if(region)return blockOp('erase');edit(row,col,null);updateRow(false)};
$('undo').onclick=()=>{
 unmark();endTake();skip.fill(null);if(!undo.length)return;
 const snapshot=undo.pop();
 if(snapshot.lengthEdit)patterns[snapshot.selected].rows=snapshot.lengthEdit;
 snapshot.notes.forEach((data,i)=>{
  const missing=(patterns[i].rows??32)-data.length;
  patterns[i].data=missing>0?data.concat(seq(missing)):data
 });
 if(!playing&&selected!==snapshot.selected)cue(false,snapshot.selected);
 else{switchPattern(selected);updateRow(false)}
 hint('Restored previous notes.')
};
$('clear').onclick=()=>{pause();checkpoint();for(let i=0;i<activeRows;i++)block[i].fill(null);full();select(0,col,true);hint('Empty pattern. Use Undo to restore the previous pattern.')};
for(const [id,first] of [['muteAll',4],['muteSamples',0]])$(id).onclick=()=>{
 const state=!mute.slice(first,first===4?TRACKS:4).every(Boolean);mute.fill(state,first,first===4?TRACKS:4);refresh()
};

for(const [id,modal] of [['wiring','route'],['help','guide'],['connect','midi']])$(id).onclick=()=>{pause();$(modal).showModal()};
$('noteSkip').onchange=()=>noteSkip=$('noteSkip').value=clamp($('noteSkip').value,0,127);
$('patternRows').onchange=()=>{
 const n=clamp($('patternRows').value,1,128);$('patternRows').value=n;
 if(n===activeRows)return;
 endTake();checkpoint();undo.at(-1).lengthEdit=activeRows;
 patterns[selected].rows=n;
 if(n>block.length)block.push(...seq(n-block.length));
 skip.fill(null);switchPattern(selected);updateRow(true)
};
function shiftTrack(insert){
 unmark();pause();
 const last=activeRows-1,previous=undo.at(-1);
 const tail=previous?.insertRow===row&&previous.track===col&&previous.selected===selected?previous.notes[selected][last][col]:null;
 checkpoint();
 if(insert){
  Object.assign(undo.at(-1),{insertRow:row,track:col});
  for(let r=last;r>row;r--)block[r][col]=block[r-1][col];
  block[row][col]=null
 }else{
  for(let r=row;r<last;r++)block[r][col]=block[r+1][col];
  block[last][col]=tail
 }
 full();updateRow(false);hint('Single track edited • Undo restores the previous notes')
}
document.addEventListener('keydown',e=>{
 if(e.altKey||document.querySelector('dialog[open]')||e.target.matches('input,select:not(#choose)'))return;
 if(e.ctrlKey||e.metaKey){
  if(e.key.toLowerCase()==='i'){e.preventDefault();$('bank').click();return}
  const op={a:'all',c:'copy',x:'cut',v:'paste',b:'duplicate',z:'undo',d:e.shiftKey?'double':null}[e.key.toLowerCase()];
  if(op){e.preventDefault();if(!e.repeat)$(op==='undo'?'undo':'block'+op).click()}return
 }
 if(e.key==='Escape'){unmark();return}
 const k=e.key.toLowerCase(),arrows={arrowdown:[1,0],arrowup:[-1,0],arrowleft:[0,-1],arrowright:[0,1]};
 if(e.shiftKey&&['enter','delete','backspace'].includes(k)){
  e.preventDefault();if(!e.repeat)shiftTrack(k==='enter');return
 }
 if(e.shiftKey&&['Comma','Period'].includes(e.code)){
  e.preventDefault();$('noteSkip').value=noteSkip+(e.code==='Period'?1:-1);$('noteSkip').onchange();return
 }
 if(e.shiftKey&&arrows[k]){
  e.preventDefault();
  if(!e.repeat){
   const [vertical,horizontal]=arrows[k];
   if(vertical)browsePattern(vertical);else browseStep(horizontal)
  }
  return
 }
 if(e.target===$('choose'))return;
 if(k==='f2'){e.preventDefault();if(!e.repeat)toggleRecord();return}
 if(k===' '){e.preventDefault();if(!e.repeat)play();return}
 if(arrows[k]){e.preventDefault();const [r,i]=arrows[k];if(!playing||i)select(row+r,col+i,true);return}
 if(k==='delete'||k==='backspace'){e.preventDefault();$('erase').click();return}
 const idx='zsxdcvgbhnjmq2w3er5t6y7u'.indexOf(k);
 if(idx<0||e.repeat||k.length!==1)return;
 e.preventDefault();
 const mapped=col<4&&pads[col],id=instruments[col]-1+(mapped?idx:0);
 if(mapped&&idx>=samples[instruments[col]-1].cuts){hint('Outside pad map. Start at Z.');return}
 const n=mapped?48:keyBase(col)+idx,v=clamp($('vel').value,1,127);
 startAudio();if(playing){liveNote(e.code||k,n,v,id);return}
 const cell=col>=4&&!noteSkip?chord(block[row][col],n,v):sampleCell(col,n,v,id);
 if(cell){edit(row,col,cell);sound(col,n,v,300,id);select(row+noteSkip,col,true)}
});
document.addEventListener('keyup',e=>release(e.code||e.key.toLowerCase()));
window.addEventListener('blur',()=>{releaseAll();if(testTimer!==null)$('endTest').click()});
window.addEventListener('pagehide',pause);document.addEventListener('visibilitychange',()=>{if(document.hidden)pause()});
let testTimer=null,testTrack=null;
function stopTest(){
 clearTimeout(testTimer);testTimer=null;
 if(testTrack!==null){off(testTrack);testTrack=null}
 $('startTest').disabled=!port;$('endTest').disabled=true;$('testCount').disabled=false
}
$('test').onclick=()=>{
 pause();
 $('testOutput').textContent=port?'Output · '+port.name:'Select an output with the FM-1 button first.';
 $('testLog').textContent=port?'Ready · MIDI note 60 · velocity 62':'Preview only · no external output';
 $('check').showModal()
};
$('startTest').onclick=()=>{
 if(!port||testTimer!==null)return;
 const tracks=Array.from({length:+$('testCount').value},(_,j)=>j+4).filter(i=>!disabled(i));
 const sent=[];
 $('startTest').disabled=true;$('endTest').disabled=false;$('testCount').disabled=true;
 function next(){
  if(!tracks.length||!port||!$('check').open){
   stopTest();$('testLog').textContent=sent.length?'Sent on channels '+sent.join(', '):'All selected tracks are off';return
  }
  testTrack=tracks.shift();
  const ch=channels[testTrack-4];
  $('testLog').textContent='M'+(testTrack-3)+' → CH '+ch+' · Note 60';
  sent.push(ch);sound(testTrack,60,62,230);
  testTimer=setTimeout(next,700)
 }
 next()
};
$('endTest').onclick=()=>{stopTest();$('testLog').textContent='Stopped'};
$('check').onclose=stopTest;
function route(p){
 pause();port=p;displayMidi();if($('check').open)$('check').close();
 $('state').textContent=port?'Output · '+port.name:'Preview uses eight local FM sounds.';
 hint(port?'External notes enabled. Monitor the FM-1 audio output.':'Preview active • All twelve tracks play locally.');
 $('midi').close()
}
$('scan').onclick=async()=>{
 try{
  if(!navigator.requestMIDIAccess)throw Error('Use a Web MIDI browser such as Chrome on localhost.');
  access=await navigator.requestMIDIAccess({sysex:false});
  access.onstatechange=()=>{if(port&&port.state==='disconnected')route(null)};
  $('device').length=1;
  for(const p of access.outputs.values())$('device').add(new Option(p.name,p.id));
  $('info').textContent=access.outputs.size?'Choose an output, then press Use selected output.':'No MIDI outputs detected. Check the USB data cable and rescan.'
 }catch(err){$('info').textContent='MIDI unavailable. '+err.message}
};
$('use').onclick=async()=>{
 const p=access?.outputs.get($('device').value);
 if(!p||p.state==='disconnected'){$('info').textContent='Select an available output first.';return}
 try{await p.open();if($('midi').open)route(p)}catch(err){$('info').textContent=err.message}
};
$('preview').onclick=()=>route(null);
function iff(ab){
 const view=new DataView(ab),ascii=i=>String.fromCharCode(...new Uint8Array(ab,i,4));
 if(ascii(0)!=='FORM'||ascii(8)!=='8SVX')throw Error('Choose an IFF 8SVX or WAV file.');
 let hz,d;
 for(let p=12;p+8<=ab.byteLength;){
  const n=view.getUint32(p+4),key=ascii(p);p+=8;
  if(p+n>ab.byteLength)throw Error('Truncated IFF chunk');
  if(key==='VHDR'){
   if(n<20||view.getUint8(p+15)!==0||view.getUint8(p+14)>1)throw Error('Use uncompressed, single-octave 8SVX.');
   hz=view.getUint16(p+12)
  }
  if(key==='CHAN'&&view.getUint32(p)===6)throw Error('Use a mono 8SVX.');
  if(key==='BODY')d=new Int8Array(ab,p,n);
  p+=n+(n%2)
 }
 if(!hz||!d?.length)throw Error('Missing 8SVX sample data');return {hz,d}
}
$('load').onclick=()=>{loadInto=null;$('sample').click()};
$('sample').onchange=async e=>{
 const f=e.target.files[0],lane=s,slot=loadInto??(instruments[s]-1),bank=samples;loadInto=null;if(!f)return;e.target.value='';pause();
 try{
  if(f.size>8000000)throw Error('Use a sample under 8 MB.');
  const raw=await f.arrayBuffer();let a;
  if(new DataView(raw).getUint32(0)===0x464f524d)a=iff(raw);
  else{
   startAudio();const buf=await audio.decodeAudioData(raw);
   if(buf.duration>10)throw Error('Use a sample up to 10 seconds.');
   const hz=16574,ctx=new OfflineAudioContext(1,Math.ceil(hz*buf.duration),hz);
   const src=ctx.createBufferSource();src.buffer=buf;src.connect(ctx.destination);src.start();
   const mono=(await ctx.startRendering()).getChannelData(0);
   a={hz,d:Int8Array.from(mono,x=>clamp(x*127,-128,127))}
  }
  if(a.d.length>10*a.hz)throw Error('Use a sample up to 10 seconds.');
  a.name=f.name.replace(/\.[^.]*$/,'').slice(0,32);
  if(bank!==samples)return;
  if(bankBytes(samples)-(samples[slot]?.d.length||0)+a.d.length>8388608)throw Error('Bank exceeds 8 MiB');
  if(samples[slot]?.cuts)a.cuts=samples[slot].cuts;
  while(samples.length<slot)samples.push(null);
  samples[slot]=a;instruments[lane]=slot+1;pads[lane]=false;
  refresh();displaySample();hint('Loaded '+f.name+' into instrument '+two(slot+1)+'. Save project to keep it.')
 }catch(err){hint('Import failed • '+err.message)}
};
function encode(a){
 let str='';for(let i=0;i<a.length;i+=8192)str+=String.fromCharCode(...new Uint8Array(a.buffer,a.byteOffset+i,Math.min(8192,a.length-i)));
 return btoa(str)
}
function renderFM(arr,i,f,hz,len){
 const idx=(i-4)%4;
   for(let j=0;j<arr.length;j++){
    const t=j/hz,a=2*Math.PI*f*t;
    const mod=[2.6,3.8,1.8,.85,1.2,4.1,2.5,1.5][i-4]*Math.exp(-[10,5,14,1][idx]*t);
    arr[j]=.69*Math.sin(a+mod*Math.sin(a*[1,3.01,2,1.005,3,4.07,1.5,2.002][i-4]))*Math.min(1,t/(idx===3?.06:.004),(len-t)/.016)*Math.exp(-t*[2,3,9,.65][idx])
   }
}
$('freeze').onclick=()=>{
 if(port||isKit(m)||disabled(m))return;
 const hz=16574,frames=new Float32Array(hz);
 renderFM(frames,m,440*2**(-21/12),hz,1);
 const bytes=new Uint8Array(48+hz),v=new DataView(bytes.buffer);
 const text=(idx,t)=>bytes.set(new TextEncoder().encode(t),idx);
 text(0,'FORM');v.setUint32(4,bytes.length-8);text(8,'8SVXVHDR');
 v.setUint32(16,20);v.setUint32(20,hz);v.setUint16(32,hz);bytes[34]=1;
 v.setUint32(36,65536);text(40,'BODY');v.setUint32(44,hz);
 for(let j=0;j<hz;j++)bytes[48+j]=Math.round(127*frames[j]);
 const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([bytes],{type:'application/octet-stream'}));
 a.download='Phase-'+names[m].replace(/ /g,'-')+'-C3.8svx';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),10000);
 hint('Exported one local '+names[m]+' note at C-3. Select a sample track and load the 8SVX to play it there.')
};

// Rectangular editing. Dragging the row-number gutter selects all twelve tracks.
function unmark(){
 if(region){
  document.querySelectorAll('.marked').forEach(el=>el.classList.remove('marked'));
  $('region').textContent='Drag cells or row numbers to select'
 }
 region=null;drag=null
}
function highlight(r,c,h,w){
 document.querySelectorAll('.marked').forEach(el=>el.classList.remove('marked'));
 region={r,c,h,w};
 for(let a=r;a<r+h;a++)for(let b=c;b<c+w;b++)$('x'+a+'_'+b).classList.add('marked');
 $('region').textContent=hex(r)+'–'+hex(r+h-1)+' · '+h+' rows × '+w+' tracks'
}
function beginDrag(e,r,c,all){
 if(e.button!==0)return;
 e.preventDefault();$('grid').focus({preventScroll:true});
 if(playing){if(!all)select(row,c);return}
 select(r,c);drag={r,c,all};
 if(all)highlight(r,0,1,TRACKS);
 else if(block[r][c]){startAudio();playCell(block[r][c],c,true)}
}
function extendDrag(r,c){
 if(!drag||playing)return;
 const {r:a,c:b,all}=drag;
 highlight(Math.min(r,a),all?0:Math.min(c,b),1+Math.abs(r-a),all?TRACKS:1+Math.abs(c-b))
}
function endDrag(){
 if(drag&&region){row=region.r;col=region.c;updateRow(false)}
 drag=null
}
window.addEventListener('mouseup',endDrag);
window.addEventListener('blur',endDrag);
document.addEventListener('mousemove',e=>{
 if(!drag)return;
 const grid=$('grid'),bounds=grid.getBoundingClientRect();
 const direction=e.clientY<bounds.top+12?-1:e.clientY>bounds.bottom-12?1:0;
 if(direction){
  grid.scrollTop+=direction*14;
  const r=clamp(Math.floor((grid.scrollTop+e.clientY-bounds.top)/23),0,activeRows-1);
  extendDrag(r,clamp(Math.floor((e.clientX-bounds.left-42)/$('strip0').getBoundingClientRect().width),0,TRACKS-1))
 }
});
function blockOp(op){
 if(op==='all'){highlight(0,0,activeRows,TRACKS);return}
 let {r,c,h,w}=region||{r:row,c:col,h:1,w:1};
 if(op==='double'){r=c=0;h=activeRows;w=TRACKS}
 const dest=r+(['double','duplicate'].includes(op)?h:0);
 if(op==='paste'&&!clip){hint('Copy or cut some cells first.');return}
 if(op!=='copy')pause();
 const data=op==='paste'?structuredClone(clip):structuredClone(block.slice(r,r+h).map(line=>line.slice(c,c+w)));
 h=data.length;w=data[0].length;
 if(dest+h>128||c+w>TRACKS){hint('Block exceeds 128 rows or 12 tracks. Nothing changed.');return}
 if(data.some(line=>line.some((a,i)=>c+i<4&&a?.[3]?.length))){hint('Paste chords into a MIDI track.');return}
 if(op==='copy'||op==='cut'){
  data.forEach(line=>line.forEach((v,i)=>{if(v&&c+i<4)line[i]=[v[0],v[1],v[2]||0,slotOf(v,c+i)+1]}));
  clip=data
 }
 if(op==='copy'){hint('Copied. Click the destination and choose Paste.');return}
 checkpoint();
 if(dest+h>activeRows){
  undo.at(-1).lengthEdit=activeRows;patterns[selected].rows=dest+h;
  if(block.length<dest+h)block.push(...seq(dest+h-block.length))
 }
 data.forEach((line,a)=>line.forEach((value,b)=>{
  if(value?.[3]&&(c+b<4)!==(typeof value[3]==='number'))value=value.slice(0,value[2]?3:2);
  block[dest+a][c+b]=op==='cut'||op==='erase'?null:value
 }));
 switchPattern(selected);full();
 select(op==='double'?0:dest,op==='double'?col:c,true);
 if(op!=='double')highlight(dest,c,h,w);
 hint(op==='double'?'Pattern doubled. Both halves are independent.':'Edited '+h+' rows × '+w+' tracks. Undo restores the previous notes.')
}
for(const op of ['all','cut','copy','paste','duplicate','double'])$('block'+op).onclick=()=>blockOp(op);
