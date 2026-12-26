'use strict';
// Each song step refers to a pattern. Repeats re-use the same note data.
let projectName='First Light', patterns=[{name:'Original',data:block}], selected=0;
let order=[{pattern:0,repeats:1}],songMode=false,loop=true,stepIndex=0,pass=1;
const patternLabel=i=>hex(i)+' · '+patterns[i].name;
function fillPatterns(el,index){
 el.replaceChildren(...patterns.map((p,i)=>new Option(patternLabel(i),i)));
 el.value=index
}
function showPosition(){
 $('position').textContent=songMode?
  'Song '+(stepIndex+1)+'/'+order.length+' · ×'+pass+'/'+order[stepIndex].repeats+' · P'+hex(selected):
  'Pattern '+hex(selected)+' · '+activeRows+' rows';
 $('patternRows').value=activeRows;
 $('choose').value=selected;
 for(const [id,active] of [['pattern',!songMode],['song',songMode]]){
  $(id).classList.toggle('on',active);$(id).setAttribute('aria-pressed',String(active))
 }
}
function refreshProject(){
 $('projectTitle').textContent=projectName;
 document.title=projectName+' · PHASE 1200';
 fillPatterns($('choose'),selected);showPosition()
}
function switchPattern(i){
 const change=block!==patterns[i].data||activeRows!==(patterns[i].rows??32);
 activeRows=patterns[i].rows??32;row%=activeRows;
 selected=i;block=patterns[i].data;
 if(change){unmark();full()}
 showPosition()
}
function navigate(asSong,index){
 // Live changes only replace the source for the next tick. Leave the clock
 // and sounding voices alone, including notes held across a pattern switch.
 songMode=asSong;stepIndex=asSong?index:0;pass=1;
 switchPattern(asSong?order[stepIndex].pattern:index);
 if(playing)updateRow(false);
 else select(0,col,true)
}
function cue(asSong,index=0){
 pause();navigate(asSong,index)
}
function browsePattern(delta){
 if(patterns.length===1){hint('One pattern • Use + New or Duplicate to add another.');return}
 navigate(false,(selected+delta+patterns.length)%patterns.length)
}
function browseStep(delta){
 const current=songMode?stepIndex:order.findIndex(step=>step.pattern===selected);
 const index=current<0?(delta>0?0:order.length-1):(current+delta+order.length)%order.length;
 navigate(true,index)
}
function following(){
 if(!songMode)return {pattern:selected,step:0,iteration:1};
 if(pass<order[stepIndex].repeats)return {pattern:selected,step:stepIndex,iteration:pass+1};
 const next=stepIndex+1;
 if(next===order.length&&!loop)return null;
 const step=next%order.length;
 return {pattern:order[step].pattern,step,iteration:1}
}
function advance(){
 if(row<activeRows-1){row++;return true}
 const next=following();
 if(!next){cue(true);hint('End of song.');return false}
 row=0;stepIndex=next.step;pass=next.iteration;switchPattern(next.pattern);return true
}
function addPattern(copy){
 if(patterns.length>=64){hint('This project has 64 patterns.');return}
 patterns.push({name:copy?(patterns[selected].name.slice(0,19)+' copy'):'Pattern '+hex(patterns.length),rows:activeRows,data:copy?structuredClone(block):seq(Math.max(activeRows,32))});
 // Keep a live take undoable even if a new pattern is added mid-take.
 if(recording&&takeStarted)undo.at(-1).notes.push(patterns.at(-1).data.map(line=>line.slice()));
 navigate(false,patterns.length-1);refreshProject();
 hint('Pattern '+hex(selected)+' created • Arrange → Add step links it into the song.')
}
$('pattern').onclick=()=>navigate(false,selected);
$('choose').onchange=()=>navigate(false,+$('choose').value);
$('song').onclick=()=>navigate(true,playing?Math.max(0,order.findIndex(step=>step.pattern===selected)):0);
$('addPattern').onclick=()=>addPattern(false);
$('copyPattern').onclick=()=>addPattern(true);
function duration(){
 const total=order.reduce((n,step)=>n+step.repeats*(patterns[step.pattern].rows??32),0),seconds=Math.round(total*ms()/1000);
 $('duration').textContent=total/4+' beats · '+Math.floor(seconds/60)+':'+String(seconds%60).padStart(2,'0')
}
function orderUI(){
 $('steps').replaceChildren();
 order.forEach((step,i)=>{
  const line=document.createElement('div');line.className='flex'+(songMode&&i===stepIndex?' current':'');
  line.innerHTML='<span>'+String(i+1).padStart(2,'0')+'</span><select aria-label="Step '+(i+1)+' pattern"></select><label>× <input aria-label="Step '+(i+1)+' repeats" type="number" min="1" max="64"></label>';
  const list=line.querySelector('select'),count=line.querySelector('input');
  fillPatterns(list,step.pattern);count.value=step.repeats;
  list.onchange=()=>{step.pattern=+list.value;arrangementChanged()};
  count.onchange=()=>{count.value=step.repeats=clamp(count.value,1,64);arrangementChanged()};
  function action(text,label,fn,disabled=false){
   const b=document.createElement('button');b.textContent=text;b.title=label;b.ariaLabel=label+' '+(i+1);b.disabled=disabled;b.onclick=fn;line.append(b)
  }
  function swap(dest){
   [order[i],order[dest]]=[order[dest],order[i]];arrangementChanged();orderUI()
  }
  action('↑','Move earlier',()=>swap(i-1),i===0);
  action('↓','Move later',()=>swap(i+1),i===order.length-1);
  action('−','Remove step',()=>{order.splice(i,1);arrangementChanged();orderUI()},order.length===1);
  action('Cue','Start at step',()=>{$('arranger').close();cue(true,i)});
  $('steps').append(line)
 });
 $('append').disabled=order.length>=256;duration()
}
function arrangementChanged(){
 if(songMode){stepIndex=Math.min(stepIndex,order.length-1);pass=1;switchPattern(order[stepIndex].pattern);select(0,col,true)}
 duration()
}
$('arrange').onclick=()=>{
 pause();$('loop').checked=loop;fillPatterns($('renameIndex'),selected);
 $('patternName').value=patterns[selected].name;orderUI();$('arranger').showModal()
};
$('renameIndex').onchange=()=>$('patternName').value=patterns[+$('renameIndex').value].name;
$('renamePattern').onclick=()=>{
 const index=+$('renameIndex').value;
 patterns[index].name=$('patternName').value.trim()||'Pattern '+hex(index);
 refreshProject();fillPatterns($('renameIndex'),index);orderUI()
};
$('append').onclick=()=>{
 if(order.length>=256)return;
 order.push({pattern:+$('renameIndex').value,repeats:1});orderUI();$('steps').scrollTop=$('steps').scrollHeight
};
$('loop').onchange=()=>loop=$('loop').checked;
$('done').onclick=()=>$('arranger').close();
$('playSong').onclick=()=>{$('arranger').close();cue(true);play()};
refreshProject();
