// Sample workspace. The project keeps its original buffer until Apply.
#define WX 112
#define WY 188
#define WW 976
#define WH 208
#define WAV_RATE 16574
enum {NORM=1,REV=2,FADEIN=4,FADEOUT=8};
static struct {
 Sample src;
 int slot,first,last,fx,anchor,drag,zoom,view,end;
 int8_t *preview;
} ed;
static int bankPos,fromBank;
static void beginSlices(void);
static void openBank(void);
static void hushPreview(void){
 if(ed.preview){setTone(0,(Tone){0});free(ed.preview);ed.preview=NULL;}
}
static void closeEditor(void){
 hushPreview();free(ed.src.pcm);memset(&ed,0,sizeof ed);modal=0;dirty=1;
}
static void stageSample(Sample s){
 int id=fromBank?bankPos:instrument(col);
 closeEditor();ed.src=s;ed.slot=id;ed.last=ed.end=s.size;modal=EDITOR;
 status("Drag to select. B slices the selection. Enter replaces instrument %02d across all patterns. Esc cancels.",id+1);
}
static void editSlot(void){
 if(col>=4){status("Select a sample track, S1 to S4.");return;}
 stop();int id=fromBank?bankPos:instrument(col);
 Sample s=p.sm[id];
 if(!s.pcm){
  ed.slot=id;browse(SAMPLES);status("Choose a WAV or 8SVX for instrument %02d.",id+1);return;
 }
 s.pcm=malloc(s.size);
 if(!s.pcm){status("Out of memory.");return;}
 memcpy(s.pcm,p.sm[id].pcm,s.size);stageSample(s);
}
static unsigned le16(const u8 *p){return p[0]+256u*p[1];}
static unsigned le32(const u8 *p){return le16(p)+(le16(p+2)<<16);}
static void put32(u8 *p,unsigned v){EACH(i,4)p[i]=(u8)(v>>(8*i));}
static float readPCM(const u8 *p,int bytes,int fp){
 if(fp){float f;memcpy(&f,p,4);return isfinite(f)?fminf(1,fmaxf(-1,f)):0;}
 switch(bytes){
 case 1:return (int)*p-128;
 case 2:return (int16_t)le16(p)/256.f;
 case 3:return (int32_t)((le16(p)<<8)|((unsigned)p[2]<<24))/16777216.f;
 default:return (int32_t)le32(p)/16777216.f;
 }
}
// Decode PCM explicitly so 24-bit stereo works with older SDL versions.
static int decodeWav(const u8 *b,size_t size,Sample *a){
 if(size<12||memcmp(b,"RIFF",4)||memcmp(b+8,"WAVE",4))return 0;
 const u8 *fmt=NULL,*raw=NULL;unsigned data=0,fs=0;
 for(size_t j=12;j+8<=size;){
  unsigned n=le32(b+j+4);if(n>size-j-8)return 0;
  if(!memcmp(b+j,"fmt ",4)){fmt=b+j+8;fs=n;}
  if(!memcmp(b+j,"data",4)){raw=b+j+8;data=n;}
  j+=8+n+(n&1);
 }
 if(!raw||!fmt||fs<16)return 0;
 int type=le16(fmt),ch=le16(fmt+2),bits=le16(fmt+14),bytes=bits/8;
 unsigned rate=le32(fmt+4);
 if(type==65534&&fs>=40)type=le16(fmt+24);
 if((type!=1&&!(type==3&&bits==32))||ch<1||ch>2||!rate||rate>384000||
    bits%8||bytes<1||bytes>4||le16(fmt+12)!=ch*bytes)return 0;
 unsigned frames=data/(ch*bytes);
 if(!frames||frames>60*rate)return 0;
 a->hz=WAV_RATE;a->size=(int)(((uint64_t)frames*WAV_RATE+rate-1)/rate);
 a->pcm=malloc(a->size);if(!a->pcm)return 0;
 // Average each output interval in source frames, including fractional edges.
 EACH(i,a->size){
  uint64_t t=(uint64_t)i*rate,limit=(uint64_t)frames*WAV_RATE;
  uint64_t end=t+rate<limit?t+rate:limit;
  float sum=0;unsigned weights=(unsigned)(end-t)*ch;
  unsigned frame=t/WAV_RATE;
  while(t<end){
   uint64_t next=(uint64_t)(frame+1)*WAV_RATE;if(next>end)next=end;
   EACH(c,ch)sum+=readPCM(raw+(frame*ch+c)*bytes,bytes,type==3)*(float)(next-t);
   t=next;frame++;
  }
  a->pcm[i]=clamp((int)roundf(sum*(type==3?128.f:1.f)/weights),-128,127);
 }
 return 1;
}
static int readSample(const char *path,Sample *a){
 struct stat st;
 if(stat(path,&st)||!S_ISREG(st.st_mode)||st.st_size>32*1024*1024||st.st_size<16){
  status("File missing or outside the 32 MiB import limit.");return 0;
 }
 FILE *f=fopen(path,"rb");if(!f){status("Cannot read sample.");return 0;}
 size_t size=st.st_size;u8 *b=malloc(size);
 int ok=b&&fread(b,1,size,f)==size;fclose(f);
 if(ok&&!memcmp(b,"RIFF",4))ok=decodeWav(b,size,a);
 else if(ok&&!memcmp(b,"FORM",4)&&!memcmp(b+8,"8SVX",4)){
  for(size_t j=12;j+8<=size;){
   unsigned n=be(b+j+4);u8 *d=b+j+8;if(n>size-j-8){ok=0;break;}
   if(!memcmp(b+j,"VHDR",4)&&n>=20){a->hz=d[12]*256+d[13];if(d[14]>1||d[15])ok=0;}
   if(!memcmp(b+j,"CHAN",4)&&n>=4&&be(d)==6)ok=0;
   if(!memcmp(b+j,"BODY",4)&&!a->pcm&&n>0&&n<=655350){a->size=n;a->pcm=malloc(n);if(a->pcm)memcpy(a->pcm,d,n);}
   j+=8+n+(n&1);
  }
 }else ok=0;
 free(b);
 if(!ok||!a->pcm||!a->size||a->size>60*a->hz){
  free(a->pcm);a->pcm=NULL;status("Use mono/stereo PCM WAV or uncompressed mono 8SVX up to 60 seconds.");return 0;
 }
 const char *name=strrchr(path,'/');snprintf(a->name,sizeof a->name,"%.75s",name?name+1:path);
 return 1;
}
static void preview(int8_t *pcm,int count,int hz){
 hushPreview();
 if(!dev){free(pcm);status("Audio unavailable.");return;}
 ed.preview=pcm;
 Tone t={0};t.pcm=pcm;t.count=count;t.speed=hz/(float)RATE;t.gain=.36f;t.len=(int)ceil(count*(double)RATE/hz);
 setTone(0,t);status("Preview   %.3f seconds",count/(double)hz);
}
static void importPath(const char *path,int listen){
 if(col>=4){status("Choose S1-S4 before importing a sample.");return;}
 Sample a={0};if(!readSample(path,&a))return;
 stop();
 if(listen)preview(a.pcm,a.size,a.hz);else stageSample(a);
}
static void importChoice(int listen){
 if(!fileCount)return;
 char path[300];snprintf(path,sizeof path,"Samples/%s",files[focusLine]);importPath(path,listen);
}
static int8_t *renderSelection(void){
 int n=ed.last-ed.first;int8_t *out=malloc(n);
 if(!out){status("Out of memory.");return NULL;}
 int peak=0;
 EACH(i,n){
  int value=ed.src.pcm[ed.fx&REV?ed.last-1-i:ed.first+i];
  if(abs(value)>peak)peak=abs(value);
  out[i]=value;
 }
 float scale=(ed.fx&NORM)&&peak?127.f/peak:1.f;
 int fade=clamp(ed.src.hz/20,1,n/2+1);
 EACH(i,n){
  float v=out[i]*scale;
  if((ed.fx&FADEIN)&&i<fade)v*=i/(float)fade;
  if((ed.fx&FADEOUT)&&n-1-i<fade)v*=(n-1-i)/(float)fade;
  out[i]=clamp((int)roundf(v),-128,127);
 }
 return out;
}
static int exportWav(const int8_t *pcm,int n,int hz,char *path){
 if(mkdir("Samples",0755)&&errno!=EEXIST)return 0;
 int fd=-1;
 for(int i=1;i<=9999;i++){
  snprintf(path,80,"Samples/S%d-%04d.wav",col+1,i);
  fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0644);
  if(fd>=0||errno!=EEXIST)break;
 }
 if(fd<0)return 0;
 FILE *f=fdopen(fd,"wb");if(!f){close(fd);remove(path);return 0;}
 u8 h[44]={0};memcpy(h,"RIFF",4);put32(h+4,36+n+(n&1));memcpy(h+8,"WAVEfmt ",8);
 put32(h+16,16);h[20]=1;h[22]=1;put32(h+24,hz);put32(h+28,hz);h[32]=1;h[34]=8;
 memcpy(h+36,"data",4);put32(h+40,n);
 fwrite(h,1,sizeof h,f);EACH(i,n)fputc(pcm[i]+128,f);if(n&1)fputc(0,f);
 int ok=!ferror(f)&&!fflush(f)&&!fsync(fd);if(fclose(f))ok=0;
 if(!ok)remove(path);
 return ok;
}
static void editorKey(SDL_Keycode k,int shift){
 dirty=1;ed.drag=0;hushPreview();
 int n=ed.last-ed.first;
 switch(k){
 case SDLK_ESCAPE:closeEditor();if(fromBank)modal=BANK;status("Sample unchanged.");return;
 case 'b':beginSlices();return;
 case SDLK_i:case SDLK_F9:browse(SAMPLES);status("Choose from Phase1200/Samples, or drag a WAV from the desktop.");return;
 case SDLK_a:ed.first=ed.view=ed.zoom=0;ed.last=ed.end=ed.src.size;break;
 case SDLK_z:
  ed.zoom=!ed.zoom;ed.view=ed.zoom?ed.first:0;ed.end=ed.zoom?ed.last:ed.src.size;break;
 case SDLK_n:ed.fx^=NORM;break;
 case SDLK_r:ed.fx^=REV;break;
 case SDLK_f:ed.fx^=FADEIN;break;
 case SDLK_g:ed.fx^=FADEOUT;break;
 case SDLK_LEFT:case SDLK_RIGHT:{
  int d=k==SDLK_LEFT?-1:1;
  if(shift)ed.last=clamp(ed.last+d,ed.first+1,ed.end);
  else ed.first=clamp(ed.first+d,ed.view,ed.last-1);
  break;}
 case SDLK_BACKSPACE:ed.fx=0;editorKey(SDLK_a,0);break;
 case SDLK_SPACE:case SDLK_w:case SDLK_RETURN:case SDLK_KP_ENTER:{
  if(k!=SDLK_w&&k!=SDLK_SPACE&&n>10*ed.src.hz){status("Select 10 seconds or less to fit a tracker sample.");return;}
  int8_t *out=renderSelection();if(!out)return;
  if(k==SDLK_SPACE){preview(out,n,ed.src.hz);return;}
  if(k==SDLK_w){
   char path[80];int ok=exportWav(out,n,ed.src.hz,path);free(out);
   status(ok?"Exported %s. Enter applies to track.":"WAV export failed. Check USB space and write permissions.",ok?path:"");return;
  }
  int id=ed.slot;
  if(bankBytes()-p.sm[id].size+n>PCM_LIMIT){free(out);status("Bank full. Shorten this selection or free unused slots.");return;}
  Sample a=ed.src;a.pcm=out;a.size=n;a.cuts=p.sm[id].cuts;
  closeEditor();free(p.sm[id].pcm);p.sm[id]=a;
  if(fromBank){p.pick[col]=id+1;p.pads[col]=0;fromBank=0;}
  status("Instrument %02d updated. F4 saves the bank with your project.",id+1);return;}
 default:return;
 }
 status("Space previews edits. Backspace resets. Enter applies. Esc cancels.");
}
typedef struct {int x,y,w;const char *name;SDL_Keycode key;int color,fx;} EditButton;
static const EditButton controls[]={
 {112,132,144,"Import WAV  I",SDLK_i,GOLD,0},{264,132,152,"Preview  Space",SDLK_SPACE,MINT,0},
 {112,444,120,"All  A",SDLK_a,FACE,0},{240,444,120,"Zoom  Z",SDLK_z,FACE,0},
 {368,444,136,"Normalize  N",SDLK_n,FACE,NORM},{512,444,120,"Reverse  R",SDLK_r,FACE,REV},
 {640,444,120,"Fade in  F",SDLK_f,FACE,FADEIN},{768,444,120,"Fade out  G",SDLK_g,FACE,FADEOUT},
 {896,444,192,"Reset  Backspace",SDLK_BACKSPACE,FACE,0},
 {112,522,176,"Export WAV  W",SDLK_w,FACE,0},{304,522,166,"Slice break  B",'b',GOLD,0},{736,522,144,"Cancel  Esc",SDLK_ESCAPE,FACE,0},
 {888,522,200,"Trim + apply  Enter",SDLK_RETURN,MINT,0}
};
static int sampleX(int i){return WX+(int)((int64_t)(i-ed.view)*WW/(ed.end-ed.view));}
static int sampleAt(int x){return ed.view+(int)(((int64_t)clamp(x-WX,0,WW)*(ed.end-ed.view)+WW/2)/WW);}
static void dragSelection(int x){
 int v=sampleAt(x);if(v==ed.anchor)return;
 ed.first=v<ed.anchor?v:ed.anchor;ed.last=v>ed.anchor?v:ed.anchor;dirty=1;
}
static void editorClick(int x,int y,int clicks){
 EACH(i,COUNT(controls)){
  const EditButton *b=controls+i;
  if(x>=b->x&&x<b->x+b->w&&y>=b->y&&y<b->y+28){editorKey(b->key,0);return;}
 }
 if(y>=WY-12&&y<=WY+WH+12&&x>=WX-6&&x<=WX+WW+6){
  if(clicks>=2){editorKey(SDLK_a,0);return;}
  hushPreview();ed.drag=1;
  if(abs(x-sampleX(ed.first))<=8)ed.anchor=ed.last;
  else if(abs(x-sampleX(ed.last))<=8)ed.anchor=ed.first;
  else ed.anchor=sampleAt(x);
 }
}
static void editorPanel(void){
 box(84,74,1032,500,NAVY);box(87,77,1026,494,FACE);box(91,81,1018,34,BLUE);
 text(111,90,LITE,"S%d  /  EDIT INSTRUMENT %02d    %.60s",col+1,ed.slot+1,ed.src.name);
 text(889,90,LITE,"%5d Hz    8-BIT MONO",ed.src.hz);
 EACH(i,COUNT(controls)){
  const EditButton *b=controls+i;
  int active=(ed.fx&b->fx)||(b->key==SDLK_z&&ed.zoom);
  btn(b->x,b->y,b->w,ed.zoom&&b->key==SDLK_z?"Zoom out  Z":b->name,active?BLUE:b->color);
 }
 int n=ed.last-ed.first;
 text(446,138,NAVY,"IN %8.3fs    OUT %8.3fs    LENGTH %8.3fs",ed.first/(double)ed.src.hz,ed.last/(double)ed.src.hz,n/(double)ed.src.hz);
 text(925,138,n>ed.src.hz*10?RED:NAVY,n>ed.src.hz*10?"Max slot 10s":"%7d samples",n);
 int l=sampleX(ed.first),r=sampleX(ed.last),midY=WY+WH/2;
 box(WX-3,WY-3,WW+6,WH+6,DARK);box(WX,WY,WW,WH,NAVY);
 box(l,WY,r-l,WH,0x133565);
 EACH(i,17)box(WX+i*WW/16,WY,1,WH,0x28507b);
 box(WX,midY,WW,1,0x50709a);
 int8_t *out=ed.fx?renderSelection():NULL;
 EACH(x,WW){
  int from=sampleAt(WX+x),until=sampleAt(WX+x+1);
  if(from>=ed.end)from=ed.end-1;
  if(until<=from)until=from+1;
  int lo=128,hi=-128;
  for(int j=from;j<until;j++){
   int v=out&&j>=ed.first&&j<ed.last?out[j-ed.first]:ed.src.pcm[j];
   if(v<lo)lo=v;
   if(v>hi)hi=v;
  }
  int top=midY-hi*100/128,bottom=midY-lo*100/128;
  box(WX+x,top,1,bottom-top+1,WX+x>=l&&WX+x<r?MINT:0x7388a8);
 }
 free(out);
 box(l-1,WY-4,2,WH+8,GOLD);box(r-1,WY-4,2,WH+8,GOLD);
 box(l-5,WY-8,11,9,GOLD);box(r-5,WY+WH-1,11,9,GOLD);
 EACH(i,5){
  int x=WX+i*WW/4;
  text(x-(i==4?72:i?32:0),408,NAVY,"%8.3fs",sampleAt(x)/(double)ed.src.hz);
 }
 text(112,488,NAVY,"Drag to select or move gold handles.   Left / Right nudge start.   Shift + Left / Right nudge end.   Z zooms.");
 text(489,528,NAVY,"Slice adds new instruments.");
}
