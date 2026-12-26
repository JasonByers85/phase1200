'use strict';
function project(){
 const extended=patterns.some(p=>p.data.some(line=>line.some(a=>a&&(a[3]||a[2]>32))));
 const bank=samples.length>4||instruments.some((v,i)=>v!==i+1)||patterns.some(p=>p.data.some(r=>r.some(c=>typeof c?.[3]==='number')));
 return {...(bank?{instruments,pads}:{}),version:bank?'phase-project-3':extended?'phase-project-2':'phase-project-1',name:projectName,bpm,patterns,order,loop,mode:songMode?'song':'pattern',selected,
  channels,gates,roles,mute,solo,samples:samples.map(a=>a&&({name:a.name,hz:a.hz,pcm:encode(a.d),cuts:a.cuts}))}
}
// Store the demo before any editing. Restoring parses a fresh copy.
const originalDemo=JSON.stringify(project());
let previousProject=null,workingFile=null,workingText=null,writing=false;
function readProject(o){
 const num=(v,l,h)=>Number.isInteger(v)&&v>=l&&v<=h;
 const arr=(v,n,test)=>Array.isArray(v)&&v.length===n&&v.every(test);
 const pitch=q=>Array.isArray(q)&&num(q[0],12,119)&&num(q[1],1,127);
 const bank=o.version==='phase-project-3';
 const validSlot=v=>num(v,1,64)&&!!o.samples?.[v-1];
 const validCell=(a,i)=>a===null||pitch(a)&&(a.length===2||a.length===3&&num(a[2],1,128)||
  bank&&i<4&&a.length===4&&num(a[2],0,128)&&validSlot(a[3])||
  i>=4&&a.length===4&&num(a[2],0,128)&&Array.isArray(a[3])&&a[3].length<=3&&
  a[3].every(q=>pitch(q)&&q.length===3&&num(q[2],0,128))&&new Set(notesOf(a).map(q=>q[0])).size===1+a[3].length);
 const validName=n=>typeof n==='string'&&n.length<=48;
 if(o.version==='phase-1'){
  if(!arr(o.block,32,line=>Array.isArray(line)&&line.length===8)||o.channels.length!==4||o.gates.length!==4||(o.roles&&o.roles.length!==4))throw Error();
  o.block=o.block.map(line=>line.concat(Array(4).fill(null)));
  const free=[5,6,7,8,1,2,3,4,9,10,11,12,13,14,15,16].filter(ch=>!o.channels.includes(ch));
  o.channels=o.channels.concat(free.slice(0,4));o.gates=o.gates.concat([2,3,1,6]);
  if(o.roles)o.roles=o.roles.concat(Array(4).fill('synth'));
  o.version='phase-2'
 }
 if(o.version==='phase-2'){
  Object.assign(o,{version:'phase-project-1',name:'Imported block',patterns:[{name:'Imported',data:o.block}],
   order:[{pattern:0,repeats:1}],mode:'pattern',selected:0,loop:true,mute:Array(TRACKS).fill(false),solo:Array(TRACKS).fill(false)})
 }
 if((!bank&&!['phase-project-1','phase-project-2'].includes(o.version))||!validName(o.name)||!num(o.bpm,40,240)||
   !Array.isArray(o.patterns)||!num(o.patterns.length,1,64)||!o.patterns.every(p=>validName(p.name)&&Array.isArray(p.data)&&p.data.length>=32&&p.data.length<=128&&
    (p.rows===undefined?p.data.length===32:num(p.rows,1,p.data.length))&&arr(p.data,p.data.length,line=>arr(line,TRACKS,validCell)))||
   !Array.isArray(o.order)||!num(o.order.length,1,256)||!o.order.every(s=>num(s.pattern,0,o.patterns.length-1)&&num(s.repeats,1,64))||
   !num(o.selected,0,o.patterns.length-1)||!['pattern','song'].includes(o.mode)||typeof o.loop!=='boolean'||
   !arr(o.mute,TRACKS,v=>typeof v==='boolean')||!arr(o.solo,TRACKS,v=>typeof v==='boolean')||
   (o.roles!==undefined&&!arr(o.roles,MIDI,x=>['synth','drums','off'].includes(x)))||
   !arr(o.channels,MIDI,x=>num(x,1,16))||!arr(o.gates,MIDI,x=>[1,2,3,4,6,8].includes(x))||
   (bank&&(!arr(o.instruments,4,validSlot)||!arr(o.pads,4,(v,i)=>typeof v==='boolean'&&(!v||o.samples[o.instruments[i]-1]?.cuts))))||
   !num(o.samples?.length,4,bank?64:4)||!arr(o.samples,o.samples.length,(a,i)=>i>=4&&a===null||a&&typeof a.name==='string'&&num(a.hz,1,65535)&&typeof a.pcm==='string'&&a.pcm.length<900000))throw Error();
 const decoded=o.samples.map(a=>a&&({name:a.name.slice(0,79),hz:a.hz,cuts:a.cuts,d:Int8Array.from(atob(a.pcm),x=>x.charCodeAt(0))}));
 if(bankBytes(decoded)>8388608||decoded.some(a=>a&&(!a.d.length||a.d.length>10*a.hz)))throw Error();
 let end=4;
 decoded.forEach((a,i)=>{
  if(i<end&&!a)throw Error();
  if(a?.cuts!==undefined){
   if(i<end||![4,8,16].includes(a.cuts)||i+a.cuts>decoded.length)throw Error();
   end=i+a.cuts
  }
 });
 pause();previousProject=JSON.stringify(project());workingFile=workingText=null;
 instruments=bank?o.instruments.slice():[1,2,3,4];pads=bank?o.pads.slice():[false,false,false,false];clip=null;
 patterns=o.patterns;order=o.order;loop=o.loop;projectName=o.name;
 roles=o.roles??Array(MIDI).fill('synth');samples=decoded;channels=o.channels;gates=o.gates;bpm=o.bpm;$('tempo').value=bpm;
 mute.splice(0,TRACKS,...o.mute);solo.splice(0,TRACKS,...o.solo);
 undo.length=0;port=null;s=0;m=4;col=0;
 cue(o.mode==='song',o.mode==='song'?0:o.selected);
 refreshProject();displayMidi();$('state').textContent='Preview uses eight local FM sounds.';
 hint('Project loaded • Local preview active • File → Previous project restores the last session')
}
const canWrite=typeof window.showSaveFilePicker==='function';
const fileTypes=[{description:'PHASE project',accept:{'application/json':['.json']}}];
const reserved=name=>/^(?:Jungle Pads|First Light(?: - Arrangement)?|01 Underpass|02 Night Ferry|03 Glasshouse|Kit - (?:Chamber|Garage|Jungle|LoFi)|Take-\d{4})\.phase\.json$/i.test(name);
function saveMessage(message){
 hint(message);
 if($('projectDialog').open)$('stats').textContent=message
}
function download(text,name){
 const link=document.createElement('a');
 link.href=URL.createObjectURL(new Blob([text],{type:'application/json'}));link.download=name;
 link.click();setTimeout(()=>URL.revokeObjectURL(link.href),10000)
}
async function storeProject(as=false,take=false){
 if(writing)return;
 pause();
 const draft=$('projectDialog').open?$('projectName').value.trim():projectName;
 const base=(draft||'Untitled').replace(/[^a-z0-9 _.-]/gi,'_').slice(0,48);
 if(take){
  const filename=base+' - Take '+new Date().toISOString().replace(/[:.]/g,'-')+'.phase.json';
  download(JSON.stringify(project()),filename);
  saveMessage('Take downloaded. Your working project stays open.');return
 }
 const choose=as||!workingFile;
 const proposed=(choose&&(as||reserved(base+'.phase.json'))?base.slice(0,42)+' Copy':base)+'.phase.json';
 if(!canWrite){
  const title=as?window.prompt('Name your copy',proposed.slice(0,-11)):base;
  if(!title?.trim())return;
  const name=title.trim().slice(0,48);
  download(JSON.stringify({...project(),name}),name.replace(/[^a-z0-9 _.-]/gi,'_')+'.phase.json');
  projectName=name;refreshProject();$('projectDialog').close();
  hint('Downloaded a project copy. Open the latest download to resume.');return
 }
 writing=true;
 try{
  const file=choose?await window.showSaveFilePicker({suggestedName:proposed,types:fileTypes}):workingFile;
  if(!/\.phase\.json$/i.test(file.name)||reserved(file.name))throw Error('Choose a new filename ending in .phase.json.');
  const old=await file.getFile();
  if(choose&&old.size)throw Error('That name is in use. Choose another or open it first.');
  if(!choose&&(old.size>=20000000||await old.text()!==workingText))throw Error('Project changed on disk. Save As keeps both versions.');
  const name=choose?file.name.slice(0,-11).slice(0,48):draft||projectName;
  const data=JSON.stringify({...project(),name});
  const stream=await file.createWritable();
  try{await stream.write(data);await stream.close()}catch(err){await stream.abort().catch(()=>{});throw err}
  workingFile=file;workingText=data;projectName=name;refreshProject();$('projectDialog').close();
  hint('Saved '+file.name)
 }catch(err){
  if(err.name!=='AbortError')saveMessage('Save failed. '+err.message)
 }finally{writing=false}
}
$('save').onclick=()=>storeProject();
$('saveAs').onclick=()=>storeProject(true);
$('saveTake').onclick=()=>storeProject(false,true);
if(!canWrite){$('save').textContent='Download project';$('saveAs').textContent='Download as…'}
async function openFile(f,handle=null){
 if(!f||writing)return;
 if(f.size>=20000000)throw Error();
 const text=await f.text();readProject(JSON.parse(text));
 if(handle&&!reserved(f.name)&&/\.phase\.json$/i.test(f.name)){
  workingFile=handle;workingText=text
 }
 $('projectDialog').close();hint('Opened '+f.name)
}
$('openButton').onclick=async()=>{
 if(!window.showOpenFilePicker||!canWrite){$('open').click();return}
 try{
  const [file]=await window.showOpenFilePicker({types:fileTypes});
  await openFile(await file.getFile(),file)
 }catch(err){if(err.name!=='AbortError')saveMessage('Unable to open project. Choose a PHASE JSON file.')}
};
$('open').onchange=async e=>{
 const f=e.target.files[0];e.target.value='';
 try{await openFile(f)}catch{saveMessage('Unable to open project. Choose a PHASE JSON file.')}
};
document.addEventListener('keydown',e=>{
 if(document.querySelector('dialog[open]')||e.altKey)return;
 if((e.ctrlKey||e.metaKey)&&e.key.toLowerCase()==='s'){
  e.preventDefault();if(!e.repeat)storeProject(e.shiftKey)
 }
});
$('projects').onclick=()=>{
 pause();$('projectName').value=projectName;$('previous').disabled=!previousProject;
 $('stats').textContent=(workingFile?workingFile.name+' · ':'')+patterns.length+' patterns · '+order.length+' song steps · '+bpm+' BPM';
 $('projectDialog').showModal()
};
$('renameProject').onclick=()=>{
 projectName=$('projectName').value.trim()||'Untitled';refreshProject();$('projectDialog').close()
};
$('projectName').onkeydown=e=>{if(e.key==='Enter')$('renameProject').click()};
$('previous').onclick=()=>{if(previousProject)readProject(JSON.parse(previousProject));$('projectDialog').close()};
$('restore').onclick=()=>{readProject(JSON.parse(originalDemo));$('projectDialog').close()};
$('newProject').onclick=()=>{
 const blank=JSON.parse(originalDemo);
 blank.bpm=120;blank.mode='pattern';blank.selected=0;blank.order=[{pattern:0,repeats:1}];
 blank.samples=$('keepKit').checked?project().samples:blank.samples.map(()=>({name:'Empty',hz:16574,pcm:encode(new Int8Array(256))}));
 if(blank.samples.length>4)Object.assign(blank,{version:'phase-project-3',instruments:[1,2,3,4],pads:[false,false,false,false]});
 blank.name='Untitled';blank.patterns=[{name:'Pattern 00',data:seq()}];
 readProject(blank);$('projectDialog').close()
};

$('demoSong').onclick=()=>{
 const demo=JSON.parse(originalDemo);
 const section=(name,tracks)=>({name,data:demo.patterns[0].data.map(line=>line.map((a,i)=>tracks.includes(i)?a:null))});
 demo.name='First Light - Arrangement';
 demo.patterns=[section('Intro',[0,2,4,7]),demo.patterns[0],section('Break',[1,2,3,5,6,7]),section('Outro',[2,5,7])];
 demo.order=[[0,1],[1,2],[2,1],[1,2],[3,1]].map(([pattern,repeats])=>({pattern,repeats}));
 demo.loop=false;demo.mode='song';readProject(demo);$('projectDialog').close()
};
