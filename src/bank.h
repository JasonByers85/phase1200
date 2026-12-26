// Instruments are shared by all four sample lanes. A pad map is a contiguous
// group of slots with the number of cuts stored on the first instrument.
static int confirmFree;
static void openBank(void){
 if(col>=4){status("Select S1 to S4 first.");return;}
 stop();clearBlock();bankPos=instrument(col);confirmFree=0;fromBank=1;modal=BANK;
 status("Click to hear a sample. Double-click to use it. Empty slots accept WAV and 8SVX files.");
}
static void chooseInstrument(int id,int pads){
 p.pick[col]=id+1;p.pads[col]=pads;dirty=1;
 if(pads)status("S%d   %d pads from Z    Ctrl+I opens the bank. Page Up / Down returns to pitched notes.",col+1,p.sm[id].cuts);
 else status("S%d   %02d  %s    Z plays original pitch at octave 3. Only new notes use this instrument.",col+1,id+1,p.sm[id].name);
}
static void cycleInstrument(int delta){
 int id=instrument(col);
 for(int j=0;j<BANK_SIZE;j++){
  id=wrap(id+delta,BANK_SIZE);
  if(p.sm[id].pcm){chooseInstrument(id,0);return;}
 }
}
static void listen(const int8_t *pcm,int n,int hz){
 if(!n)return;
 int8_t *copy=malloc(n);if(!copy){status("Out of memory.");return;}
 memcpy(copy,pcm,n);preview(copy,n,hz);
}
static int slotUsed(int first,int end){
 EACH(k,p.np)EACH(r,R)EACH(i,4){
  Cell c=p.pat[k].row[r][i];int id=cellSlot(c,i);
  if(c.note&&id>=first&&id<end)return 1;
 }
 return 0;
}
static void freeInstrument(void){
 int first=groupOf(bankPos);
 if(first<0)first=bankPos;
 int end=first+(p.sm[first].cuts?p.sm[first].cuts:1);
 if(first<4||!p.sm[first].pcm){status("Slots 01-04 are permanent. Import to replace their sounds.");return;}
 if(slotUsed(first,end)){status("Kept %02d-%02d. A pattern uses this sound, possibly in hidden rows.",first+1,end);return;}
 if(!confirmFree){
  confirmFree=1;status("Delete unused slots %02d-%02d? Delete again confirms and clears note undo and clipboard. Esc cancels.",first+1,end);return;
 }
 for(int id=first;id<end;id++){free(p.sm[id].pcm);p.sm[id]=(Sample){0};}
 EACH(i,4)if(instrument(i)>=first&&instrument(i)<end)p.pick[i]=p.pads[i]=0;
 confirmFree=0;resetHistory();status("Freed slots %02d-%02d. F4 saves this change.",first+1,end);
}
static const EditButton bankBtns[]={
 {84,518,110,"Hear Space",' ',FACE,0},{200,518,116,"Import  I",'i',GOLD,0},
 {322,518,108,"Edit F9",SDLK_F9,FACE,0},{436,518,128,"Pads  P",'p',BLUE,0},
 {570,518,166,"Free unused Del",SDLK_DELETE,FACE,0},
 {792,518,128,"Cancel Esc",SDLK_ESCAPE,FACE,0},{926,518,190,"Use pitch  Enter",SDLK_RETURN,MINT,0}
};
static void bankKey(SDL_Keycode k){
 dirty=1;hushPreview();
 if(k==SDLK_ESCAPE&&confirmFree){confirmFree=0;status("Kept instruments.");return;}
 if(k!=SDLK_DELETE)confirmFree=0;
 Sample *s=p.sm+bankPos;
 switch(k){
 case SDLK_ESCAPE:modal=fromBank=0;status("Instrument unchanged.");return;
 case SDLK_LEFT:case SDLK_RIGHT:case SDLK_UP:case SDLK_DOWN:
  bankPos=wrap(bankPos+(k==SDLK_LEFT?-16:k==SDLK_RIGHT?16:k==SDLK_UP?-1:1),BANK_SIZE);return;
 case SDLK_SPACE:listen(s->pcm,s->size,s->hz);return;
 case SDLK_DELETE:freeInstrument();return;
 case 'i':ed.slot=bankPos;browse(SAMPLES);status("Import to instrument %02d. Enter opens the editor.",bankPos+1);return;
 case SDLK_F9:editSlot();return;
 case 'p':{
  int id=groupOf(bankPos);
  if(id<0){status("Choose a slice group. F9 then B creates one from a loop.");return;}
  chooseInstrument(id,1);break;}
 case SDLK_RETURN:case SDLK_KP_ENTER:
  if(!s->pcm){bankKey('i');return;}
  chooseInstrument(bankPos,0);break;
 default:return;
 }
 modal=fromBank=0;
}
static void bankPanel(void){
 box(58,55,1084,515,NAVY);box(61,58,1078,509,FACE);box(65,62,1070,32,BLUE);
 int used=0;EACH(i,BANK_SIZE)used+=!!p.sm[i].pcm;
 text(84,70,LITE,"INSTRUMENT BANK   /   S%d       %02d / 64 loaded     %5.2f / 8 MiB",col+1,used,bankBytes()/1048576.);
 text(825,70,LITE,"Click to hear   Double-click to use");
 EACH(i,BANK_SIZE){
  int x=84+(i/16)*260,y=108+(i%16)*22;
  Sample *s=p.sm+i;int group=groupOf(i);
  box(x,y,252,22,i==bankPos?BLUE:i%2?NAVY:0x122542);
  text(x+6,y+3,i==instrument(col)?GOLD:s->pcm?MINT:0x7d92ac,"%02d%c",i+1,i==instrument(col)?'*':' ');
  text(x+37,y+3,s->pcm?LITE:0x849ab8,"%.21s",s->pcm?s->name:"--");
  if(group>=0)text(x+212,y+3,GOLD,"/%02d",i-group+1);
 }
 Sample *s=p.sm+bankPos;
 box(84,470,1032,36,NAVY);
 if(s->pcm){
  text(95,480,MINT,"%02d  %.52s",bankPos+1,s->name);
  text(584,480,LITE,"%5d Hz  %6.3fs    %s",s->hz,s->size/(double)s->hz,groupOf(bankPos)>=0?"P maps this group from Z":"Enter for pitched notes");
 }else text(95,480,GOLD,"Empty %02d     Enter or Import to load a sample here.",bankPos+1);
 EACH(i,COUNT(bankBtns)){
  const EditButton *b=bankBtns+i;
  int confirm=confirmFree&&b->key==SDLK_DELETE;
  btn(b->x,b->y,b->w,confirm?"Confirm delete":b->name,confirm?RED:b->color);
 }
}
static int hitButtons(const EditButton *buttons,int count,int x,int y){
 EACH(i,count){
  const EditButton *b=buttons+i;
  if(x>=b->x&&x<b->x+b->w&&y>=b->y&&y<b->y+28)return b->key;
 }
 return 0;
}
static void bankClick(int x,int y,int clicks){
 if(x>=84&&x<1124&&y>=108&&y<460){
  bankPos=(x-84)/260*16+(y-108)/22;
  bankKey(clicks>=2?SDLK_RETURN:SDLK_SPACE);return;
 }
 bankKey(hitButtons(bankBtns,COUNT(bankBtns),x,y));
}

// Render the selection once. All cut positions index the rendered audio,
// including any reversal and fades. The source and bank stay intact on cancel.
static struct {int n,pos[17],sel,steps,grab;int8_t *pcm;} slices;
static int freeRun(int n){
 int run=0;
 for(int i=4;i<BANK_SIZE;i++){
  run=p.sm[i].pcm?0:run+1;if(run==n)return i+1-n;
 }
 return -1;
}
static void splitGrid(int n){
 int len=ed.last-ed.first;
 if(len<n){status("Selection too short for %d slices.",n);return;}
 slices.sel=slices.grab=ed.drag=0;slices.n=n;
 EACH(i,n+1)slices.pos[i]=(int)((int64_t)i*len/n);
 status("Drag the gold cuts. Click a slice or play the keys from Z. Left / Right nudges the selected start.");
}
static void beginSlices(void){
 int n=ed.last-ed.first;
 if(n<4){status("Select more audio first.");return;}
 slices.pcm=renderSelection();if(!slices.pcm)return;
 modal=SLICER;slices.steps=16;splitGrid(n>=16?16:n>=8?8:4);
}
static void endSlices(void){
 hushPreview();free(slices.pcm);slices.pcm=NULL;ed.drag=0;modal=EDITOR;
}
static int sliceLen(int i){return slices.pos[i+1]-slices.pos[i];}
static void hearSlice(int i){
 slices.sel=i;dirty=1;
 listen(slices.pcm+slices.pos[i],sliceLen(i),ed.src.hz);
}
static void storeSlices(int makePattern){
 int n=slices.n,first=freeRun(n);
 if(first<0){status("Need %d consecutive empty slots after 04. Try fewer cuts or free an unused group.",n);return;}
 if(makePattern&&p.np==NP){status("Pattern limit reached. Use Add pads to keep just the slices.");return;}
 if(bankBytes()+ed.last-ed.first>PCM_LIMIT){status("Bank exceeds 8 MiB. Shorten selection or free unused slots.");return;}
 EACH(i,n)if(sliceLen(i)>10*ed.src.hz){status("Slice %d exceeds 10 seconds. Adjust the cuts or use more slices.",i+1);return;}
 Sample batch[16]={0};
 EACH(i,n){
  Sample *s=batch+i;
  s->hz=ed.src.hz;s->size=sliceLen(i);s->pcm=malloc(s->size);
  if(!s->pcm){EACH(j,i)free(batch[j].pcm);status("Out of memory. Bank unchanged.");return;}
  memcpy(s->pcm,slices.pcm+slices.pos[i],s->size);
  snprintf(s->name,sizeof s->name,"%02d %.70s",i+1,ed.src.name);
 }
 batch[0].cuts=n;
 memcpy(p.sm+first,batch,n*sizeof(Sample));
 if(makePattern){
  int k=p.np++;Pattern *part=p.pat+k;part->rows=slices.steps;
  snprintf(part->name,sizeof part->name,"Break %.40s",ed.src.name);
  EACH(i,n)part->row[i*part->rows/n][col]=(Cell){.note=48,.vel=vel,.inst=first+i+1};
  go(0,k);
 }
 endSlices();closeEditor();fromBank=0;chooseInstrument(first,1);
 status("%d slices in %02d-%02d. Play from Z, F2 records. %sF4 saves the bank.",n,first+1,first+n,makePattern?"New pattern ready. ":"");
}
static void moveCut(int i,int pos){
 if(i<=0||i>=slices.n)return;
 slices.pos[i]=clamp(pos,slices.pos[i-1]+1,slices.pos[i+1]-1);
 slices.sel=i;dirty=1;
}
static void dragCut(int x){moveCut(slices.grab,(int)((int64_t)clamp(x-WX,0,WW)*(ed.last-ed.first)/WW));}
static const EditButton sliceBtns[]={
 {112,133,78,"4 cuts",'4',FACE,0},{196,133,78,"8 cuts",'8',FACE,0},{280,133,92,"16 cuts",'1',FACE,0},
 {382,133,108,"Reset",'0',FACE,0},{500,133,156,"Hear all  Space",' ',FACE,0},
 {112,525,136,"Back  Esc",SDLK_ESCAPE,FACE,0},{258,525,160,"Rows  Tab",SDLK_TAB,FACE,0},
 {624,525,188,"Add pads  Enter",SDLK_RETURN,MINT,0},{820,525,268,"Add pads + new pattern  P",'p',GOLD,0}
};
static void sliceKey(SDL_Keycode k,int shift){
 dirty=1;ed.drag=0;hushPreview();
 switch(k){
 case SDLK_ESCAPE:endSlices();status("Back to sample editor. Nothing added.");return;
 case '4':case '8':case '1':case '0':splitGrid(k=='4'?4:k=='8'?8:k=='1'?16:slices.n);return;
 case SDLK_TAB:slices.steps=slices.steps==64?16:slices.steps*2;return;
 case SDLK_SPACE:listen(slices.pcm,ed.last-ed.first,ed.src.hz);return;
 case SDLK_UP:case SDLK_DOWN:hearSlice(wrap(slices.sel+(k==SDLK_UP?-1:1),slices.n));return;
 case SDLK_LEFT:case SDLK_RIGHT:
  moveCut(slices.sel,slices.pos[slices.sel]+(k==SDLK_LEFT?-1:1)*(shift?64:1));return;
 case SDLK_RETURN:case SDLK_KP_ENTER:case 'p':storeSlices(k=='p');return;
 default:{
  const char *key=k>0&&k<128?strchr(noteKeys,k):NULL;
  if(key&&key-noteKeys<slices.n)hearSlice(key-noteKeys);
 }
 }
}
static int cutX(int i){return WX+(int)((int64_t)slices.pos[i]*WW/(ed.last-ed.first));}
static void sliceClick(int x,int y){
 int key=hitButtons(sliceBtns,COUNT(sliceBtns),x,y);
 if(key){sliceKey(key,0);return;}
 if(x<WX||x>=WX+WW)return;
 if(y>=421&&y<457){hearSlice((x-WX)*slices.n/WW);return;}
 if(y<WY-10||y>WY+WH)return;
 for(int i=1;i<slices.n;i++)if(abs(x-cutX(i))<=5){
  hushPreview();slices.sel=slices.grab=i;ed.drag=1;return;
 }
 EACH(i,slices.n)if(x<cutX(i+1)){hearSlice(i);return;}
}
static void slicePanel(void){
 int n=slices.n,id=slices.sel,len=ed.last-ed.first,first=freeRun(n);
 box(84,74,1032,502,NAVY);box(87,77,1026,496,FACE);box(91,81,1018,34,BLUE);
 text(111,90,LITE,"S%d  /  BREAKBEAT SLICER      %.57s",col+1,ed.src.name);
 if(first<0)text(895,90,GOLD,"No free group");
 else text(895,90,LITE,"Bank %02d - %02d",first+1,first+n);
 EACH(i,COUNT(sliceBtns)){
  const EditButton *b=sliceBtns+i;
  int active=i<3&&(4<<i)==n;
  char label[32];snprintf(label,sizeof label,"%d rows  Tab",slices.steps);
  btn(b->x,b->y,b->w,b->key==SDLK_TAB?label:b->name,active?BLUE:b->color);
 }
 text(686,139,NAVY,"Cut %02d    Start %.4fs    Length %.4fs",id+1,slices.pos[id]/(double)ed.src.hz,sliceLen(id)/(double)ed.src.hz);
 box(WX-3,WY-3,WW+6,WH+6,DARK);
 EACH(i,n){
  int x=cutX(i),w=cutX(i+1)-x;
  box(x,WY,w,WH,i==id?BLUE:i%2?0x142849:NAVY);
 }
 box(WX,WY+WH/2,WW,1,0x40567a);
 EACH(x,WW){
  int a=x*len/WW,b=(x+1)*len/WW,lo=0,hi=0;
  if(b<=a)b=a+1;
  for(int j=a;j<b;j++){
   int v=slices.pcm[j];if(v<lo)lo=v;if(v>hi)hi=v;
  }
  box(WX+x,WY+WH/2-hi*94/128,1,1+hi*94/128-lo*94/128,WX+x>=cutX(id)&&WX+x<cutX(id+1)?LITE:MINT);
 }
 EACH(i,n){
  int x=cutX(i);
  if(i){box(x,WY,1,WH,GOLD);box(x-4,WY-7,9,10,GOLD);}
  int a=WX+i*WW/n,b=WX+(i+1)*WW/n;
  char key=noteKeys[i];if(key>='a')key-=32;
  box(a,421,b-a-2,36,i==id?GOLD:NAVY);
  text((a+b)/2-21,431,i==id?NAVY:MINT,"%c  %02d",key,i+1);
 }
 text(112,472,NAVY,"Drag gold lines to adjust cuts. Click a pad to audition.  Left / Right moves start by 1 sample, Shift by 64.");
 text(112,495,NAVY,"New pattern uses even spacing at %d BPM. Original tempo for %d rows is %.1f BPM. Source stays intact.",
      p.bpm,slices.steps,15.*slices.steps*ed.src.hz/len);
}
