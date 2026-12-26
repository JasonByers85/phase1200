'use strict';
// Slot IDs in saved cells and the UI begin at 01. Array indices begin at 0.
let bankIndex=0,sourceLoop,markers=[],chosen=0,dragCutIndex=0;
function groupFor(id){return samples.findIndex((a,i)=>a?.cuts&&i<=id&&id<i+a.cuts)}
function hear(a){if(a){startAudio();sound(s,48,105,0,0,a)}}
function setInstrument(id,map){
 if(!samples[id])return;
 instruments[s]=id+1;pads[s]=map;select(row,s);
 hint(map?'Play pads from Z • F2 records • Bank → Use pitched returns to notes':'Instrument '+two(id+1)+' selected for new notes on S'+(s+1))
}
function showBankSlot(i,preview=false){
 bankIndex=i;
 const a=samples[i],group=groupFor(i);
 [...$('slots').children].forEach((el,j)=>el.classList.toggle('on',i===j));
 $('bankStatus').textContent=two(i+1)+'   '+(a?a.name+' · '+(a.d.length/a.hz).toFixed(3)+'s'+(group>=0?' · Slice '+(i-group+1)+' of '+samples[group].cuts:''):'Empty · Import a sample here');
 $('useMap').disabled=group<0;$('cutSlot').disabled=$('useSlot').disabled=!a;
 $('removeSlot').disabled=!a||i<4;
 if(preview)hear(a)
}
function renderBank(){
 $('slots').replaceChildren();
 $('bankSize').textContent=' / S'+(s+1)+' · '+samples.filter(Boolean).length+' of 64 · '+(bankBytes(samples)/1048576).toFixed(2)+' MiB';
 for(let i=0;i<64;i++){
  const b=document.createElement('button'),a=samples[i];
  b.textContent=two(i+1)+(instruments[s]===i+1?'* ':'  ')+(a?.name||'—');b.className=a?'':'empty';
  b.onclick=()=>showBankSlot(i,true);b.ondblclick=()=>$(a?'useSlot':'loadSlot').click();
  $('slots').append(b)
 }
 showBankSlot(bankIndex)
}
$('bank').onclick=()=>{pause();bankIndex=instruments[s]-1;renderBank();$('bankDialog').showModal()};
$('bankDialog').onclose=()=>off(s);
$('closeBank').onclick=()=>$('bankDialog').close();
$('useSlot').onclick=()=>{$('bankDialog').close();setInstrument(bankIndex,false)};
$('useMap').onclick=()=>{$('bankDialog').close();setInstrument(groupFor(bankIndex),true)};
$('loadSlot').onclick=()=>{
 if(samples[bankIndex]&&!confirm('Replace instrument '+two(bankIndex+1)+' across all patterns?'))return;
 loadInto=bankIndex;$('bankDialog').close();$('sample').click()
};
$('removeSlot').onclick=()=>{
 const group=groupFor(bankIndex),first=group<0?bankIndex:group,end=first+(samples[first].cuts||1);
 const includes=id=>id>=first&&id<end;
 if(first<4||patterns.some(p=>p.data.some(line=>line.some((a,i)=>i<4&&a&&includes(slotOf(a,i)))))){
  $('bankStatus').textContent='Kept these sounds. At least one is used in a pattern.';return
 }
 if(!confirm('Free unused slots '+two(first+1)+' to '+two(end)+' and clear undo and clipboard?'))return;
 off(s);samples.fill(null,first,end);while(samples.length>4&&!samples.at(-1))samples.pop();
 instruments.forEach((v,i)=>{if(includes(v-1)){instruments[i]=i+1;pads[i]=false}});
 undo.length=0;clip=null;renderBank();displaySample();refresh();updateRow(false)
};
$('bankDialog').onkeydown=e=>{
 const d={ArrowLeft:-16,ArrowRight:16,ArrowDown:1,ArrowUp:-1}[e.key];
 if(d){e.preventDefault();showBankSlot((bankIndex+d+64)%64);return}
 const cmd={p:'useMap',Enter:'useSlot',i:'loadSlot',Delete:'removeSlot'}[e.key];
 if(cmd||e.key===' '){e.preventDefault();if(!e.repeat)cmd?$(cmd).click():hear(samples[bankIndex])}
};
function splitLoop(n){
 if(sourceLoop.d.length<n){$('sliceInfo').textContent='Choose a longer sample.';return}
 chosen=dragCutIndex=0;
 markers=Array.from({length:n+1},(_,i)=>Math.floor(i*sourceLoop.d.length/n));
 for(const k of [4,8,16])$('grid'+k).classList.toggle('on',k===n);
 $('chops').style.gridTemplateColumns='repeat('+n+',1fr)';$('chops').replaceChildren();
 for(let i=0;i<n;i++){
  const b=document.createElement('button');b.textContent=padKeys[i].toUpperCase()+' '+two(i+1);
  b.onclick=()=>hearPad(i);$('chops').append(b)
 }
 drawCuts()
}
function drawCuts(){
 const cv=$('sliceWave'),ctx=cv.getContext('2d'),{width:w,height:h}=cv,{d,hz}=sourceLoop;
 const x=i=>markers[i]*w/d.length;
 ctx.fillStyle='#091528';ctx.fillRect(0,0,w,h);
 ctx.fillStyle='#1952bc';ctx.fillRect(x(chosen),0,x(chosen+1)-x(chosen),h);
 ctx.fillStyle='#70edcc';
 for(let j=0;j<w;j++){
  let hi=0,lo=0;
  for(let k=Math.floor(j*d.length/w);k<(j+1)*d.length/w;k++){hi=Math.max(hi,d[k]);lo=Math.min(lo,d[k])}
  ctx.fillRect(j,h/2-hi*.73,1,1+(hi-lo)*.73)
 }
 ctx.fillStyle='#ffbd63';
 for(let i=1;i<markers.length-1;i++){ctx.fillRect(x(i),0,1,h);ctx.fillRect(x(i)-4,0,9,10)}
 [...$('chops').children].forEach((b,i)=>b.classList.toggle('on',i===chosen));
 $('sliceInfo').textContent='Cut '+two(chosen+1)+' · '+((markers[chosen+1]-markers[chosen])/hz).toFixed(3)+'s · Loop fits '+(15*+$('cutRows').value*hz/d.length).toFixed(1)+' BPM · Project stays at '+bpm+' BPM'
}
function sliceAudio(i){return {name:two(i+1)+' '+sourceLoop.name.slice(0,70),hz:sourceLoop.hz,d:sourceLoop.d.slice(markers[i],markers[i+1])}}
function hearPad(i){chosen=i;hear(sliceAudio(i));drawCuts()}
function openCuts(id){
 pause();sourceLoop=samples[id];
 if(sourceLoop.d.length<4){hint('Select a longer sample');return}
 $('sliceName').textContent=sourceLoop.name.slice(0,40);$('cutRows').value=16;
 splitLoop(sourceLoop.d.length>=16?16:sourceLoop.d.length>=8?8:4);$('sliceDialog').showModal()
}
$('cutSlot').onclick=()=>{$('bankDialog').close();openCuts(bankIndex)};
$('slicer').onclick=()=>openCuts(instruments[s]-1);
$('sliceDialog').onclose=()=>{off(s);sourceLoop=null;dragCutIndex=0};
$('closeCuts').onclick=()=>$('sliceDialog').close();
$('hearAll').onclick=()=>hear(sourceLoop);
$('cutRows').onchange=drawCuts;
for(const n of [4,8,16])$('grid'+n).onclick=()=>splitLoop(n);
$('gridReset').onclick=()=>splitLoop(markers.length-1);
function frameAt(e){
 const b=$('sliceWave').getBoundingClientRect();
 return clamp((e.clientX-b.left)*sourceLoop.d.length/b.width,0,sourceLoop.d.length-1)
}
$('sliceWave').onpointerdown=e=>{
 const t=frameAt(e),threshold=7*sourceLoop.d.length/e.currentTarget.getBoundingClientRect().width;
 dragCutIndex=markers.findIndex((m,i)=>i>0&&i<markers.length-1&&Math.abs(t-m)<threshold);
 if(dragCutIndex>0){chosen=dragCutIndex;e.currentTarget.setPointerCapture(e.pointerId);drawCuts()}
 else hearPad(markers.findIndex(x=>x>t)-1)
};
$('sliceWave').onpointermove=e=>{
 const i=dragCutIndex;if(i<=0)return;
 markers[i]=clamp(frameAt(e),markers[i-1]+1,markers[i+1]-1);drawCuts()
};
$('sliceWave').onlostpointercapture=()=>dragCutIndex=0;
function commitCuts(pattern){
 const n=markers.length-1,rows=+$('cutRows').value;
 const error=t=>$('sliceInfo').textContent=t;
 if(pattern&&patterns.length>=64)return error('Pattern limit reached. Add just the pads.');
 let start=4;
 while(start+n<=64&&samples.slice(start,start+n).some(Boolean))start++;
 if(start+n>64)return error('Need '+n+' consecutive empty slots. Free unused instruments or choose fewer cuts.');
 if(bankBytes(samples)+sourceLoop.d.length>8388608)return error('Bank exceeds 8 MiB');
 const batch=Array.from({length:n},(_,i)=>sliceAudio(i));batch[0].cuts=n;
 batch.forEach((a,i)=>samples[start+i]=a);
 if(pattern){
  const data=seq(Math.max(32,rows));
  batch.forEach((_,i)=>data[i*rows/n][s]=[48,96,0,start+i+1]);
  patterns.push({name:'Break '+sourceLoop.name.slice(0,40),rows,data});
  navigate(false,patterns.length-1);refreshProject()
 }
 $('sliceDialog').close();setInstrument(start,true)
}
$('addPads').onclick=()=>commitCuts(false);$('withPattern').onclick=()=>commitCuts(true);
$('sliceDialog').onkeydown=e=>{
 if(e.target.tagName==='SELECT'||e.metaKey||e.ctrlKey)return;
 const key=e.key.toLowerCase(),i=key.length===1?padKeys.indexOf(key):-1;
 const cmd={p:'withPattern',enter:'addPads',' ':'hearAll'}[key];
 if(cmd||i>=0){
  e.preventDefault();if(e.repeat)return;
  if(cmd)$(cmd).click();else if(i<markers.length-1)hearPad(i)
 }
};

function installJungle(demo){
 $('jungleDemo').hidden=false;
 $('jungleDemo').onclick=()=>{
  readProject(structuredClone(demo));$('projectDialog').close();
  hint('Jungle Pads · Space plays the loop. F2 records your changes. Bank → 01 → Slice opens the original break.')
 }
}
/* bundled demo */
