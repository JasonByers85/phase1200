// PHASE 1200 for Linux. SDL2 software graphics, PCM, FM and ALSA raw MIDI.
#define _FILE_OFFSET_BITS 64
#ifndef PHASE_CONSOLE
#include <SDL.h>
#endif
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdlib.h>
#include <math.h>
#include <errno.h>
#include <dirent.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include "vendor/cJSON.h"
#include "glyphs.h"
#define W 1200
#define H 640
#define N 12
#define R 128
#define DEFAULT_ROWS 32
#ifdef PHASE_CONSOLE
#include "console.h"
#define RATE audioRate
#else
#define RATE 44100
#endif
#define NP 64
#define NS 256
#define EACH(i,n) for(int i=0;i<(n);++i)
#define COUNT(x) ((int)(sizeof(x)/sizeof(*(x))))
typedef unsigned char u8;
#define POLY 4
#define BANK_SIZE 64
#define PCM_LIMIT (8*1024*1024)
#define PROJECT_LIMIT 20000000
static const char noteKeys[]="zsxdcvgbhnjmq2w3er5t6y7u";
#define VOICES (POLY*N)
typedef struct {u8 note,vel,len;} Pitch;
typedef struct {u8 note,vel,len;Pitch extra[POLY-1];u8 poly,inst;} Cell;
static Pitch pitch(Cell c,int j){return j?c.extra[j-1]:(Pitch){c.note,c.vel,c.len};}
static void putPitch(Cell *c,int j,Pitch v){
 if(j)c->extra[j-1]=v;else{c->note=v.note;c->vel=v.vel;c->len=v.len;}
}
static int countPitches(Cell c){
 int j=0;while(j<POLY&&pitch(c,j).note)j++;return j;
}
static int findPitch(Cell c,int n){
 EACH(j,POLY)if(pitch(c,j).note==n)return j;
 return -1;
}
typedef struct {char name[64];int rows;Cell row[R][N];} Pattern;
typedef struct {int pat,reps;} Step;
typedef struct {char name[80];int hz,size;int8_t *pcm;int cuts;} Sample;
typedef struct {
 char name[96];int bpm,np,ns,ch[N],role[N],gate[N],mute[N],solo[N],loop;
 Pattern pat[NP]; Step step[NS]; Sample sm[BANK_SIZE];int pick[4],pads[4];
} Project;
static Project p;
static int noteSkip=1;
static int instrument(int i){return p.pick[i]?p.pick[i]-1:i;}
static int cellSlot(Cell c,int i){return c.inst?c.inst-1:i;}
static int groupOf(int slot){
 for(int i=4;i<=slot;i++)if(i+p.sm[i].cuts>slot)return i;
 return -1;
}
static int bankBytes(void){
 int n=0;EACH(i,BANK_SIZE)n+=p.sm[i].size;return n;
}
static int clipH,clipW;

static int pat,row,col,song,step,pass,playing,rec,vel=96,octave=3,dirty=1,quit,modal,focusLine;
static double next,now;
static int rows(void){return p.pat[pat].rows;}
#ifndef PHASE_CONSOLE
static SDL_Window *win;
static SDL_Renderer *present;
static SDL_Texture *pixels;
#endif
static int directMode,mouseX=W/2,mouseY=H/2,presentError;
#ifndef PHASE_CONSOLE
static SDL_Surface *screen;
static SDL_AudioDeviceID dev;
#endif
static int mid=-1,testing,probe;
static double probeAt;
static char msg[180]="Space plays   F2 records   Shift+Up/Down pattern   F1 keys   Esc stop";
static const char *names[]={"Kick","Snare","Hat","Clap","FM Bass","Glass","Pulse","Air","Reed","Bell","Pluck","Pad"};
static const char *roles[]={"synth","drums","off"};
static int clamp(int a,int l,int h){return a<l?l:a>h?h:a;}
static int wrap(int a,int n){return (a%n+n)%n;}
static double period(void){return 15000.0/p.bpm;}
static void status(const char *fmt,...){
 va_list args;va_start(args,fmt);vsnprintf(msg,sizeof(msg),fmt,args);va_end(args);dirty=1;
}
static const char *track(int i){return i<4?p.sm[instrument(i)].name:p.role[i]==2?"Off":p.role[i]==1?"Drums":names[i];}
static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static char *pack(Sample *a){
 char *out=malloc((a->size+2)/3*4+1);if(!out)return NULL;
 int k=0;
 for(int i=0;i<a->size;i+=3){
  unsigned v=(u8)a->pcm[i]<<16;
  if(i+1<a->size)v|=(u8)a->pcm[i+1]<<8;
  if(i+2<a->size)v|=(u8)a->pcm[i+2];
  out[k++]=alphabet[v>>18];out[k++]=alphabet[v>>12&63];
  out[k++]=i+1<a->size?alphabet[v>>6&63]:'=';out[k++]=i+2<a->size?alphabet[v&63]:'=';
 }
 out[k]=0;return out;
}
static int unpack(Sample *a,const char *s){
 if(!s||strlen(s)>900000||a->hz<1||a->hz>65535)return 0;
 a->pcm=malloc(strlen(s)+1);if(!a->pcm)return 0;
 int bits=0;unsigned v=0;
 while(*s&&*s!='='){
  const char *k=strchr(alphabet,*s++);if(!k)return 0;
  v=v*64+(unsigned)(k-alphabet);bits+=6;
  if(bits>=8){bits-=8;a->pcm[a->size++]=(int8_t)(v>>bits);}
 }
 return a->size>0&&a->size<=a->hz*10;
}
typedef cJSON J;
#define GET cJSON_GetObjectItemCaseSensitive
#define AT cJSON_GetArrayItem
#define SIZE cJSON_GetArraySize
#define ADD cJSON_AddItemToArray
#define NUM cJSON_AddNumberToObject
#define STR cJSON_AddStringToObject
#define ARR cJSON_AddArrayToObject
static const char *str(J *o){return cJSON_IsString(o)?o->valuestring:"";}
static int val(J *o){return cJSON_IsNumber(o)?o->valueint:-1;}
static int flag(J *o){return cJSON_IsTrue(o);}
static J *array(J *parent){J *a=cJSON_CreateArray();ADD(parent,a);return a;}
static void dispose(Project *a){EACH(i,BANK_SIZE)free(a->sm[i].pcm);}
static void stop(void);
static void resetHistory(void);
static void disconnectMidi(void);
static int parse(J *root,Project *a,int *selection,int *mode){
 const char *version=str(GET(root,"version"));
 int bank=!strcmp(version,"phase-project-3");
 if(!bank&&strcmp(version,"phase-project-1")&&strcmp(version,"phase-project-2"))return 0;
 J *samples=GET(root,"samples");
 int total=0,end=0;
 if(!cJSON_IsArray(samples)||SIZE(samples)<4||SIZE(samples)>(bank?BANK_SIZE:4))return 0;
 EACH(i,SIZE(samples)){
  J *v=AT(samples,i);if(i>=4&&i>=end&&cJSON_IsNull(v))continue;
  Sample *sm=&a->sm[i];
  snprintf(sm->name,sizeof(sm->name),"%s",str(GET(v,"name")));sm->hz=val(GET(v,"hz"));
  if(!unpack(sm,str(GET(v,"pcm")))||(total+=sm->size)>PCM_LIMIT)return 0;
  if(GET(v,"cuts")){
   int n=val(GET(v,"cuts"));
   if(i<4||i<end||(n!=4&&n!=8&&n!=16)||i+n>SIZE(samples))return 0;
   sm->cuts=n;end=i+n;
  }
 }
 snprintf(a->name,sizeof(a->name),"%s",str(GET(root,"name")));
 a->bpm=val(GET(root,"bpm"));a->np=SIZE(GET(root,"patterns"));a->ns=SIZE(GET(root,"order"));
 a->loop=flag(GET(root,"loop"));*mode=!strcmp(str(GET(root,"mode")),"song");*selection=val(GET(root,"selected"));
 if(a->np<1||a->np>NP||a->ns<1||a->ns>NS||a->bpm<40||a->bpm>240||*selection<0||*selection>=a->np)return 0;
 EACH(i,N){
  a->mute[i]=flag(AT(GET(root,"mute"),i));a->solo[i]=flag(AT(GET(root,"solo"),i));
  if(i<4){
   if(bank){
    int id=val(AT(GET(root,"instruments"),i));
    if(id<1||id>BANK_SIZE||!a->sm[id-1].pcm)return 0;
    a->pick[i]=id;a->pads[i]=flag(AT(GET(root,"pads"),i));
    if(a->pads[i]&&!a->sm[id-1].cuts)return 0;
   }
  }else{
   a->ch[i]=val(AT(GET(root,"channels"),i-4));a->gate[i]=val(AT(GET(root,"gates"),i-4));
   if(a->ch[i]<1||a->ch[i]>16||a->gate[i]<1||a->gate[i]>8)return 0;
   const char *r=str(AT(GET(root,"roles"),i-4));a->role[i]=!strcmp(r,"off")?2:!strcmp(r,"drums");
  }
 }
 EACH(k,a->np){
  J *part=AT(GET(root,"patterns"),k),*data=GET(part,"data");
  snprintf(a->pat[k].name,64,"%s",str(GET(part,"name")));
  J *length=GET(part,"rows");
  int stored=SIZE(data),active=length?val(length):DEFAULT_ROWS;
  if(!cJSON_IsArray(data)||stored<DEFAULT_ROWS||stored>R||active<1||active>stored||
     (length&&length->valuedouble!=active)||(!length&&stored!=DEFAULT_ROWS))return 0;
  a->pat[k].rows=active;
  J *line;int ri=0;
  cJSON_ArrayForEach(line,data){
   if(SIZE(line)!=N)return 0;
   EACH(i,N){
    J *cell=AT(line,i);if(cJSON_IsNull(cell))continue;
    int size=SIZE(cell);if(!cJSON_IsArray(cell)||size<2||size>4)return 0;
    J *extra=size==4?AT(cell,3):NULL;
    Cell *dst=&a->pat[k].row[ri][i];
    if(extra&&i<4&&bank){
     int id=val(extra);if(id<1||id>BANK_SIZE||!a->sm[id-1].pcm)return 0;
     dst->inst=id;extra=NULL;
    }
    if(extra&&(i<4||!cJSON_IsArray(extra)||SIZE(extra)>=POLY))return 0;
    dst->poly=extra!=NULL;
    EACH(j,1+SIZE(extra)){
     J *part=j?AT(extra,j-1):cell;
     if(j&&(!cJSON_IsArray(part)||SIZE(part)!=3))return 0;
     int n=val(AT(part,0)),v=val(AT(part,1)),l=SIZE(part)>=3?val(AT(part,2)):0;
     if(n<12||n>119||v<1||v>127||l<0||l>R||findPitch(*dst,n)>=0)return 0;
     putPitch(dst,j,(Pitch){n,v,l});
    }
   }ri++;
  }
 }
 EACH(i,a->ns){
  J *st=AT(GET(root,"order"),i);int x=val(GET(st,"pattern")),y=val(GET(st,"repeats"));
  if(x<0||x>=a->np||y<1||y>64)return 0;
  a->step[i]=(Step){x,y};
 }
 return 1;
}
// Named projects are editable. Built-ins and numbered snapshots always fork.
static char saved[260],sourceFile[260];
static char *sourceData,*cleanProject;
static size_t sourceSize;
static int suffix(const char *s,const char *end);
static int protectedFile(const char *path){
 static const char *names[]={"First Light","Jungle Pads","First Light - Arrangement","01 Underpass",
  "02 Night Ferry","03 Glasshouse","Kit - Chamber","Kit - Garage","Kit - Jungle","Kit - LoFi"};
 if(!suffix(path,".phase.json")||path[0]=='.'||strchr(path,'/')||strchr(path,'\\'))return 1;
 int n=strlen(path)-strlen(".phase.json");
 if(n<=0||(!strncasecmp(path,"Take-",5)&&n==9&&strspn(path+5,"0123456789")==4))return 1;
 EACH(i,COUNT(names))if(strlen(names[i])==(size_t)n&&!strncasecmp(names[i],path,n))return 1;
 return 0;
}
static char *serialize(void);
static void remember(const char *path,char *data,size_t size){
 free(sourceData);free(cleanProject);
 sourceData=data;sourceSize=size;
 snprintf(sourceFile,sizeof sourceFile,"%s",path);
 cleanProject=serialize();
}
static int edited(void){
 char *text=serialize();
 int changed=!text||!cleanProject||strcmp(cleanProject,text);
 free(text);return changed;
}
static int load(const char *path){
 FILE *f=fopen(path,"rb");if(!f){status("Open failed: %.110s",path);return 0;}
 fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);
 char *buf=size>0&&size<PROJECT_LIMIT?malloc(size+1):NULL;
 J *root=NULL;
 if(buf&&fread(buf,1,size,f)==(size_t)size){buf[size]=0;root=cJSON_Parse(buf);}
 fclose(f);Project *a=calloc(1,sizeof *a);int selection=0,mode=0;
 int ok=a&&root&&parse(root,a,&selection,&mode);cJSON_Delete(root);
 if(!ok){free(buf);if(a)dispose(a);free(a);status("Invalid PHASE project: %.100s",path);return 0;}
 stop();resetHistory();dispose(&p);p=*a;free(a);
 song=mode;pat=song?p.step[0].pat:selection;row=step=pass=col=0;
 remember(path,buf,(size_t)size);
 status("Opened %.100s   |   F4 Save project",path);return 1;
}
static char *serialize(void){
 int extended=0;J *o=cJSON_CreateObject();STR(o,"name",p.name);NUM(o,"bpm",p.bpm);
 NUM(o,"selected",pat);STR(o,"mode",song?"song":"pattern");cJSON_AddBoolToObject(o,"loop",p.loop);
 J *mute=ARR(o,"mute"),*solo=ARR(o,"solo"),*ch=ARR(o,"channels"),*gate=ARR(o,"gates"),*role=ARR(o,"roles"),*samples=ARR(o,"samples");
 EACH(i,N){
  ADD(mute,cJSON_CreateBool(p.mute[i]));ADD(solo,cJSON_CreateBool(p.solo[i]));
  if(i>=4){ADD(ch,cJSON_CreateNumber(p.ch[i]));ADD(gate,cJSON_CreateNumber(p.gate[i]));ADD(role,cJSON_CreateString(roles[p.role[i]]));}
 }
 int used=BANK_SIZE,bank=0;
 while(used>4&&!p.sm[used-1].pcm)used--;
 EACH(i,used){
  Sample *s=&p.sm[i];
  if(!s->pcm){ADD(samples,cJSON_CreateNull());continue;}
  J *a=cJSON_CreateObject();ADD(samples,a);STR(a,"name",s->name);NUM(a,"hz",s->hz);
  if(s->cuts)NUM(a,"cuts",s->cuts);
  char *txt=pack(s);if(!txt){cJSON_Delete(o);return NULL;}STR(a,"pcm",txt);free(txt);
 }
 bank=used>4;
 EACH(i,4)if(instrument(i)!=i)bank=1;
 J *patterns=ARR(o,"patterns"),*order=ARR(o,"order");
 EACH(k,p.np){
  J *a=cJSON_CreateObject();ADD(patterns,a);STR(a,"name",p.pat[k].name);J *grid=ARR(a,"data");
  Pattern *part=&p.pat[k];int stored=part->rows>DEFAULT_ROWS?part->rows:DEFAULT_ROWS;
  for(int r=R-1;r>=stored;r--){
   int used=0;EACH(i,N)used|=part->row[r][i].note;
   if(used){stored=r+1;break;}
  }
  if(part->rows!=DEFAULT_ROWS||stored!=DEFAULT_ROWS)NUM(a,"rows",part->rows);
  EACH(r,stored){J *line=array(grid);EACH(i,N){
    Cell c=p.pat[k].row[r][i];if(!c.note){ADD(line,cJSON_CreateNull());continue;}
    int count=countPitches(c),v[]={c.note,c.vel,c.len};
    int alternate=i<4&&cellSlot(c,i)!=i;
    J *cell=cJSON_CreateIntArray(v,alternate||c.len||c.poly||count>1?3:2);ADD(line,cell);
    if(alternate){ADD(cell,cJSON_CreateNumber(c.inst));bank=1;}
    if(c.len>32||c.poly||count>1)extended=1;
    if(c.poly||count>1){
     J *extra=array(cell);
     for(int j=1;j<count;j++){Pitch q=pitch(c,j);int data[]={q.note,q.vel,q.len};ADD(extra,cJSON_CreateIntArray(data,3));}
    }
  }}
 }
 EACH(i,p.ns){J *a=cJSON_CreateObject();ADD(order,a);NUM(a,"pattern",p.step[i].pat);NUM(a,"repeats",p.step[i].reps);}
 if(bank){
  J *picks=ARR(o,"instruments"),*pads=ARR(o,"pads");
  EACH(i,4){ADD(picks,cJSON_CreateNumber(instrument(i)+1));ADD(pads,cJSON_CreateBool(p.pads[i]));}
 }
 STR(o,"version",bank?"phase-project-3":extended?"phase-project-2":"phase-project-1");
 char *txt=cJSON_PrintUnformatted(o);cJSON_Delete(o);return txt;
}
static int sameFileData(const char *path,const char *data,size_t len){
 struct stat st;
 if(!data||lstat(path,&st)||!S_ISREG(st.st_mode)||st.st_size!=(off_t)len)return 0;
 FILE *f=fopen(path,"rb");if(!f)return 0;
 char block[4096];int ok=1;
 while(len){
  size_t n=len<sizeof block?len:sizeof block;
  if(fread(block,1,n,f)!=n||memcmp(block,data,n)){ok=0;break;}
  len-=n;data+=n;
 }
 fclose(f);return ok;
}
static int writeVerified(int fd,const char *path,const char *data,size_t len){
 size_t done=0;
 while(done<len){
  ssize_t n=write(fd,data+done,len-done);
  if(n<0&&errno==EINTR)continue;
  if(n<=0)break;
  done+=n;
 }
 int ok=done==len&&!fsync(fd);
 if(close(fd))ok=0;
 if(ok&&sameFileData(path,data,len))return 1;
 unlink(path);status("Could not verify the write. Check disk space and permissions.");return 0;
}
static int saveTake(void){
 stop();char *txt=serialize();if(!txt){status("Out of memory.");return 0;}
 char path[64];int ok=0;
 for(int i=1;i<=9999;i++){
  snprintf(path,sizeof path,"Take-%04d.phase.json",i);
  int fd=open(path,O_CREAT|O_EXCL|O_WRONLY,0644);
  if(fd<0&&errno==EEXIST)continue;
  if(fd<0){status("Take failed. %s",strerror(errno));break;}
  if(writeVerified(fd,path,txt,strlen(txt))){
   strcpy(saved,path);ok=1;status("Snapshot saved as %s. Project unchanged.",path);
  }
  break;
 }
 if(!ok&&errno==EEXIST)status("No free Take numbers.");
 free(txt);return ok;
}
// For updates, flush and compare a sibling file before replacing the old version.
static int saveNamed(const char *name){
 stop();int updating=!name;
 char path[260],oldName[sizeof p.name];strcpy(oldName,p.name);
 if(updating)strcpy(path,sourceFile);
 else snprintf(path,sizeof path,"%s.phase.json",name);
 if(protectedFile(path)){status("Choose a different project name.");return 0;}
 if(!updating)snprintf(p.name,sizeof p.name,"%s",name);
 char *txt=serialize();int ok=0;
 if(!txt){status("Save failed. Out of memory.");goto failed;}
 size_t len=strlen(txt);
 if(len>=PROJECT_LIMIT){status("Project exceeds the load limit. Shorten a sample first.");goto failed;}
 if(updating){
  char temp[]=".phase-save-XXXXXX";
  int fd=mkstemp(temp);
  if(fd<0){status("Save failed. %s",strerror(errno));goto failed;}
  if(!writeVerified(fd,temp,txt,len))goto failed;
  if(!sameFileData(path,sourceData,sourceSize)){
   unlink(temp);status("Project changed or missing on disk. Use Save As to keep your edits.");goto failed;
  }
  if(rename(temp,path)){
   status("Unable to replace project. %s",strerror(errno));unlink(temp);goto failed;
  }
 }else{
  int fd=open(path,O_CREAT|O_EXCL|O_WRONLY,0644);
  if(fd<0){
   if(errno==EEXIST)status("Name already in use. Choose another name.");
   else status("Cannot create project. %s",strerror(errno));
   goto failed;
  }
  if(!writeVerified(fd,path,txt,len))goto failed;
 }
 int dir=open(".",O_RDONLY|O_DIRECTORY);
 if(dir>=0){fsync(dir);close(dir);}
 remember(path,txt,len);strcpy(saved,path);status("Project saved    %s",path);ok=1;
failed:
 if(!ok){strcpy(p.name,oldName);free(txt);}
 return ok;
}
// Audio callback reads only the voice table and immutable sample buffers.
typedef struct {int on,n,hw,channel,key,atP,atR,atCol;double until,began;} Active;
typedef struct {const int8_t *pcm;int count,age,len;float pos,speed,gain,phase,delta,mod,depth,decay,env,fall,attack;} Tone;
static Tone tones[VOICES];
static Active voices[VOICES];
static float wave[4096];
static float osc(float a){return wave[(int)a&4095];}
static void mixer(void *ctx,Uint8 *stream,int size){
 (void)ctx;int16_t *out=(int16_t*)stream;
 Tone *active[VOICES];int count=0;
 EACH(i,VOICES)if(tones[i].age<tones[i].len)active[count++]=&tones[i];
 for(int k=0;k<size/4;k++){
  float mix=0;
  EACH(i,count){
   Tone *v=active[i];if(v->age>=v->len)continue;
   if(v->pcm){
    if((int)v->pos<v->count)mix+=v->pcm[(int)v->pos]*(v->gain/128.f);
    v->pos+=v->speed;
   }else{
    float fade=fminf(1.f,fminf(v->age*v->attack,(v->len-v->age)/650.f));
    mix+=osc(v->phase+v->depth*osc(v->phase*v->mod))*v->env*v->gain*fade;
    v->phase+=v->delta;v->env*=v->fall;v->depth*=v->decay;
   }
   v->age++;
  }
  out[k*2]=out[k*2+1]=(int16_t)(fminf(.98f,fmaxf(-.98f,mix))*32767);
 }
}
static void setTone(int i,Tone t){
#ifdef PHASE_CONSOLE
 pthread_mutex_lock(&audioLock);
 tones[i]=t;
 pthread_mutex_unlock(&audioLock);
#else
 if(dev)SDL_LockAudioDevice(dev);
 tones[i]=t;
 if(dev)SDL_UnlockAudioDevice(dev);
#endif
}
#include "midi_usb.h"
static int sendmsg3(int code,int n,int v){
 if(transmitMidi(code,n,v))return 1;
 status("MIDI write failed: %s. Stop and reconnect the device.",strerror(errno));return 0;
}
static void releaseVoice(int i){
 Active *a=voices+i;if(!a->on)return;
 if(a->hw)sendmsg3(0x80+a->channel,a->n,0);
 else setTone(i,(Tone){0});
 if(a->key&&a->atP>=0){
  Cell *c=&p.pat[a->atP].row[a->atR][a->atCol];
  int j=findPitch(*c,a->n);
  if(j>=0){
   Pitch q=pitch(*c,j);q.len=clamp((int)((now-a->began)/period()+.5),1,R);
   putPitch(c,j,q);
  }
 }
 a->on=0;dirty=1;
}
static void off(int track){EACH(j,POLY)releaseVoice(track+j*N);}
static void keyUp(int key){EACH(i,VOICES)if(voices[i].on&&voices[i].key==key)releaseVoice(i);}
static int sounding(int track){EACH(j,POLY)if(voices[track+j*N].on)return 1;return 0;}
static int heldPitch(int track,int n){
 EACH(j,POLY){Active *v=voices+track+j*N;if(v->on&&v->key&&v->n==n)return 1;}
 return 0;
}
static void silence(void){EACH(i,N)off(i);}
static int allowed(int i){
 if(p.mute[i]||p.role[i]==2)return 0;
 EACH(j,N)if(p.solo[j]&&p.role[j]!=2)return p.solo[i];
 return 1;
}
static void triggerSlot(int i,int n,int vel0,int rows,int key,int atP,int atR,int sample){
 if(p.role[i]==2)return;
 int slot=i;
 if(i<4)off(i);
 else{
  int freeSlot=-1,oldest=-1;
  EACH(j,POLY){
   int id=i+j*N;Active *v=&voices[id];
   if(v->on&&v->n==n)releaseVoice(id);
   if(!v->on&&freeSlot<0)freeSlot=id;
   if(v->on&&!v->key&&(oldest<0||v->began<voices[oldest].began))oldest=id;
  }
  slot=freeSlot>=0?freeSlot:oldest;
  if(slot<0){status("Four notes held. Release a key first.");return;}
  releaseVoice(slot);
 }
 int hw=i>=4&&mid>=0,channel=p.ch[i]-1;
 double duration=rows*period()*.93;
 if(key)duration=R*period();
 if(hw){
  EACH(j,VOICES)if(voices[j].on&&voices[j].hw&&voices[j].channel==channel&&voices[j].n==n)releaseVoice(j);
  if(!sendmsg3(0x90+channel,n,vel0))return;
 }else{
  Tone t={0};t.gain=vel0/127.f*.22f;
  if(i<4||p.role[i]==1){
   int id=i<4?sample:n==36||n==35?0:n==38||n==40?1:n==39?3:2;
   Sample *sm=&p.sm[id];t.pcm=sm->pcm;t.count=sm->size;t.gain*=1.22f;
   t.speed=(float)sm->hz/RATE*(i<4?exp2f((n-48)/12.f):1.f);
   duration=fmin(30000.,1000.*sm->size/t.speed/RATE);
  }else{
   static const float ratio[]={1,3.01,2,1.005,3,4.07,1.5,2.002},amount[]={2.6,3.8,1.8,.85,1.2,4.1,2.5,1.5},decay[]={10,5,14,1},fall[]={2,3,9,.65};
   t.delta=4096*440.f*exp2f((n-69)/12.f)/RATE;t.mod=ratio[i-4];
   t.depth=amount[i-4]*651.899f;t.decay=expf(-decay[i%4]/RATE);
   t.attack=1.f/((i%4==3?.06f:.004f)*RATE);t.env=.69f;t.fall=expf(-fall[i%4]/RATE);
  }
  t.len=(int)(duration*RATE/1000);setTone(slot,t);
 }
 voices[slot]=(Active){1,n,hw,channel,key,atP,atR,i,now+duration,now};dirty=1;
}
static void trigger(int i,int n,int velocity,int length,int key,int k,int r){
 triggerSlot(i,n,velocity,length,key,k,r,i<4?instrument(i):0);
}
static void disconnectMidi(void){
 silence();
 if(mid>=0){
#ifdef __linux__
  if(midiIndex>=0&&ports[midiIndex].ep)ioctl(mid,USBDEVFS_RELEASEINTERFACE,&ports[midiIndex].iface);
#endif
  close(mid);
 }
 mid=-1;midiIndex=-1;
}
static void chooseMidi(void){
 stop();int was=midiIndex;disconnectMidi();
 scanMidi("/dev/snd","/sys/bus/usb/devices");
 if(!midiCount)return;
 if(was+1>=midiCount){status("Local FM preview. F6 selects a MIDI output.");return;}
 midiIndex=was+1;
 struct MidiPort *p=ports+midiIndex;
 mid=open(p->path,p->ep?O_RDWR|O_CLOEXEC:O_WRONLY|O_NONBLOCK);
#ifdef __linux__
 if(mid>=0&&p->ep&&ioctl(mid,USBDEVFS_CLAIMINTERFACE,&p->iface)<0){
  int err=errno;close(mid);mid=-1;errno=err;
 }
#endif
 if(mid<0)status("Cannot open %s: %s. F6 cycles ports.",p->path,strerror(errno));
 else status("Connected %s. F7 tests active tracks. Monitor synth audio separately.",p->label);
 fprintf(stderr,"%s\n",msg);fflush(stderr);
}
typedef struct {Pattern data;int id,insertAt,insertTrack;} Undo;
static Undo undo[32];static int undoCount,recPat=-1,skip[N],skipMask[N];
static struct {int active,pattern,drag,top,bottom,left,right,anchor,column,all,view;double edgeAt;} mark;
static void clearBlock(void){mark.active=mark.drag=0;}
static void blockScroll(void);
static void resetHistory(void){clearBlock();clipH=clipW=0;undoCount=0;recPat=-1;}
static void snap(int k){
 if(undoCount==32){memmove(undo,undo+1,31*sizeof(Undo));undoCount--;}
 undo[undoCount++]=(Undo){.data=p.pat[k],.id=k,.insertAt=-1};
}
static void stop(void){
 playing=rec=testing=0;recPat=-1;silence();memset(skip,0,sizeof skip);dirty=1;
}
static void playCell(int i,Cell c,int mask,int audition){
 if(!allowed(i))return;
 int count=countPitches(c);
 // Legacy steps retrigger even when the previous gate extends beyond this row.
 if(i>=4&&count==1&&!c.poly&&!mask){
  EACH(j,POLY){int id=i+j*N;if(!voices[id].key)releaseVoice(id);}
 }
 EACH(j,count){
  Pitch q=pitch(c,j);
  if(!(mask&(1<<j))&&!heldPitch(i,q.note))
   triggerSlot(i,q.note,q.vel,audition?2:q.len?q.len:p.gate[i],0,-1,0,cellSlot(c,i));
 }
}
static void playRow(void){
 EACH(i,N){
  Cell c=p.pat[pat].row[row][i];
  if(c.note)playCell(i,c,skip[i]==pat*R+row+1?skipMask[i]:0,0);
  skip[i]=skipMask[i]=0;
 }dirty=1;
}
static void start(void){clearBlock();testing=0;playing=1;next=now+period();playRow();}
static int following(int *st,int *rep){
 if(!song)return pat;
 if(++*rep>=p.step[*st].reps){
  *rep=0;
  if(++*st>=p.ns){*st=0;if(!p.loop)return -1;}
 }
 return p.step[*st].pat;
}
static void advance(void){
 row=(row+1)%rows();
 if(!row){
  int dest=following(&step,&pass);
  if(dest<0){stop();pat=p.step[0].pat;status("End of song");return;}
  pat=dest;
 }
 playRow();
}
static void tick(void){
 blockScroll();
 EACH(i,VOICES)if(voices[i].on&&now>=voices[i].until)releaseVoice(i);
 if(playing&&now>=next){advance();next+=period();if(next<now)next=now+period();}
 if(testing&&now>=probeAt){
  while(probe<N&&p.role[probe]==2)probe++;
  if(probe>=N){testing=0;status("Test finished. If sounds followed selection, check the device MIDI IN setting.");}
  else {trigger(probe,60,62,2,0,-1,0);voices[probe].until=now+230;status("Test M%d > CH %d    note 60",probe-3,p.ch[probe]);probe++;probeAt=now+700;}
 }
}
static void go(int mode,int dest){
 clearBlock();
 song=mode;pass=0;step=mode?wrap(dest,p.ns):0;pat=mode?p.step[step].pat:wrap(dest,p.np);
 row=playing?row%rows():0;
 dirty=1;
}
static void enter(int key,int idx){
 clearBlock();
 if(p.role[col]==2)return;
 int n=clamp((octave+1)*12+idx-(p.role[col]==1?12:0),12,119);
 int r=row,k=pat,hold=playing&&col>=4;
 int sample=0;
 if(col<4){
  sample=instrument(col);
  if(p.pads[col]){
   if(idx>=p.sm[sample].cuts){status("Outside slice map. Use the first %d keys from Z.",p.sm[sample].cuts);return;}
   sample+=idx;n=48;
  }
  off(col);
 }
 if(hold){
  EACH(j,POLY){
   int id=col+j*N;if(voices[id].on&&voices[id].n==n)releaseVoice(id);
  }
  int held=0;EACH(j,POLY){Active *v=&voices[col+j*N];if(v->on&&v->key&&v->n!=n)held++;}
  if(held==POLY){status("Four notes held. Release a key first.");return;}
 }
 if(!playing||rec){
  int early=playing&&next-now<period()/2;
  if(early){
   if(row==rows()-1){int st=step,re=pass,dest=following(&st,&re);if(dest>=0)k=dest;else early=0;}
   if(early)r=(row+1)%rows();
  }
  Cell *c=&p.pat[k].row[r][col];
  int stack=col>=4&&(rec||!noteSkip);
  int part=stack?findPitch(*c,n):0;
  if(part<0)part=countPitches(*c);
  if(part==POLY){status("Chord full. Four notes fit in one MIDI cell.");return;}
  if(!rec||recPat!=k){snap(k);recPat=k;}
  if(!stack)*c=(Cell){0};
  if(stack)c->poly=1;
  if(col<4)c->inst=sample+1;
  putPitch(c,part,(Pitch){n,vel,0});
  int dest=early?k*R+r+1:0;
  if(skip[col]!=dest)skipMask[col]=0;
  skip[col]=dest;if(early)skipMask[col]|=1<<part;
 }
 if(allowed(col))triggerSlot(col,n,vel,hold?32:2,hold?key:0,rec?k:-1,r,sample);
 if(!playing)row=(row+noteSkip)%rows();
 dirty=1;
}
static char files[10032][260];static int fileCount;
static int compareFile(const void *x,const void *y){return strcasecmp(x,y);}
static int suffix(const char *s,const char *end){
 size_t n=strlen(s),m=strlen(end);return n>=m&&!strcasecmp(s+n-m,end);
}
enum {HELP=1,FILES,ORDER,SAMPLES,EXIT,EDITOR,BANK,SLICER,FILEMENU,EDITMENU,CREATE,SETROWS,SETSKIP,SAVEFORM};
static void browse(int type){
 stop();modal=type;focusLine=0;fileCount=0;
 DIR *dir=opendir(type==FILES?".":"Samples");if(!dir)return;
 struct dirent *f;while((f=readdir(dir))&&fileCount<COUNT(files)){
  const char *s=f->d_name;
  if(s[0]=='.'||(type==FILES?!suffix(s,".json"):!(suffix(s,".wav")||suffix(s,".8svx")||suffix(s,".iff"))))continue;
  snprintf(files[fileCount++],260,"%s",s);
 }
 closedir(dir);qsort(files,fileCount,sizeof files[0],compareFile);
}
static unsigned be(const u8 *x){return ((unsigned)x[0]<<24)|(x[1]<<16)|(x[2]<<8)|x[3];}
#define NAVY 0x09152b
#define FACE 0xbec7d2
#define DARK 0x34445d
#define LITE 0xf1faff
#define BLUE 0x1952bc
#define MINT 0x70edcc
#define GOLD 0xffbd63
#define RED 0xbf2237
static void box(int x,int y,int w,int h,int color){
#ifdef PHASE_CONSOLE
 int x0=clamp(x,0,W),x1=clamp(x+w,0,W),end=clamp(y+h,0,H);
 for(int j=clamp(y,0,H);j<end;j++)for(int i=x0;i<x1;i++)canvas[j][i]=color;
#else
 SDL_Rect rect={x,y,w,h};SDL_FillRect(screen,&rect,(Uint32)color);
#endif
}
static void text(int x,int y,int color,const char *fmt,...){
 char s[256];va_list args;va_start(args,fmt);vsnprintf(s,sizeof s,fmt,args);va_end(args);
 for(const unsigned char *t=(unsigned char*)s;*t&&x<W;t++,x+=8){
  const u8 *g=glyph[*t>=32&&*t<127?*t-32:31];
  for(int j=0;j<16&&y+j<H;j++){
   if(y+j<0)continue;
#ifdef PHASE_CONSOLE
   Uint32 *dest=canvas[y+j];
#else
   Uint32 *dest=(Uint32*)((u8*)screen->pixels+(y+j)*screen->pitch);
#endif
   for(int k=0;k<8&&x+k<W;k++)if(x+k>=0&&(g[j]&(128>>k)))dest[x+k]=color;
  }
 }
}
static void btn(int x,int y,int w,const char *label,int color){
 box(x,y,w,28,LITE);box(x+2,y+2,w-2,26,DARK);box(x+2,y+2,w-4,24,color);
 text(x+(w-8*(int)strlen(label))/2,y+6,(color==BLUE||color==RED)?LITE:NAVY,"%s",label);
}
#include "sample_editor.h"
#include "bank.h"
enum {FILEBTN,EDITBTN,PLAY,RECORD,STOP,MODE,PREV,NEXT,ARRANGE,MIDI,TEST,HELPBTN,
      NEW,COPY,OPEN,SAVE,SAVEAS,TAKE,QUIT,NEWPROJECT,LENGTH,SKIPROWS,UNDO,INSERTROW,DELETEROW,ALLCELLS,CUTBLOCK,COPYBLOCK,PASTEBLOCK,DUPBLOCK,DOUBLEPAT,CLEARBLOCK};
static const char *keys[]={"File","Edit","Play","Record","Stop","Pattern","< Pat","Pat >","Arrange","MIDI","Test","Keys"};
static const int widths[]={66,66,70,78,62,82,62,62,82,62,58,58};
static int left(int b){int x=4;EACH(i,b)x+=widths[i]+3;return x;}
static int firstRow(void){if(mark.drag)return mark.view;return rows()>22?clamp(row-10,0,rows()-22):0;}
static int firstLine(void){int count=modal==ORDER?p.ns:fileCount;return clamp(focusLine-7,0,count>14?count-14:0);}
static int exitFrom,exitChoice,opening;
static void requestSave(int as,int after);
static const struct {int x,w,color;SDL_Keycode key;const char *label;} exitButtons[]={
 {280,224,MINT,SDLK_s,"Save & Exit  [S]"},
 {520,224,0xffc7c7,SDLK_q,"Exit without saving  [Q]"},
 {760,160,FACE,SDLK_ESCAPE,"Cancel  [Esc]"}
};
enum {EXIT_Y=354};
static int exitDraft(void){return ed.src.pcm&&(exitFrom==EDITOR||exitFrom==SAMPLES);}
static void exitPanel(void){
 box(254,222,700,208,NAVY);box(250,218,700,208,LITE);box(253,221,694,202,FACE);
 box(256,224,688,28,BLUE);text(270,230,LITE,opening?"Open another project":"Exit PHASE 1200");
 box(272,266,656,66,NAVY);text(284,277,MINT,"%.78s",p.name);
 if(exitDraft())text(284,303,LITE,"Apply to instrument %02d and save this project before exiting?",ed.slot+1);
 else text(284,303,LITE,opening?"Save changes before opening another project?":"Save changes to this project before exiting?");
 EACH(i,COUNT(exitButtons)){
  int x=exitButtons[i].x,w=exitButtons[i].w;
  if(i==exitChoice)box(x-4,EXIT_Y-4,w+8,36,BLUE);
  const char *label=exitButtons[i].label;
  if(!i&&exitDraft())label="Apply, Save & Exit  [S]";
  if(opening&&i!=2)label=i?"Discard & Open  [Q]":"Save & Open  [S]";
  btn(x,EXIT_Y,w,label,exitButtons[i].color);
 }
 text(280,396,NAVY,"%s",directMode?"Shut down THEA1200 before removing the USB stick.":"Use Left / Right to choose, then press Enter.");
}
static void exitKey(SDL_Keycode k,int shift){
 if(k==SDLK_TAB||k==SDLK_LEFT||k==SDLK_RIGHT){
  exitChoice=wrap(exitChoice+((k==SDLK_LEFT||(k==SDLK_TAB&&shift))?-1:1),COUNT(exitButtons));
  return;
 }
 if(k==SDLK_RETURN||k==SDLK_KP_ENTER)k=exitButtons[exitChoice].key;
 if(k==SDLK_ESCAPE)modal=exitFrom;
 if(k==SDLK_q){if(opening)browse(FILES);else quit=1;}
 if(k==SDLK_s){
  if(exitDraft()){
   modal=EDITOR;editorKey(SDLK_RETURN,0);
   if(modal==EDITOR)return;
  }
  modal=0;requestSave(0,opening?OPEN:QUIT);
 }
}
#include "blocks.h"
#include "project_menu.h"
static void panel(void){
 if(modal>=FILEMENU){projectPanel();return;}
 if(modal==EXIT){exitPanel();return;}
 if(modal==BANK){bankPanel();return;}
 if(modal==SLICER){slicePanel();return;}
 if(modal==EDITOR){editorPanel();return;}
 box(143,84,916,486,NAVY);box(146,87,910,480,FACE);box(150,91,902,26,BLUE);
 text(164,96,LITE,"%s",modal==HELP?"PHASE 1200  /  Keyboard":modal==ORDER?"Song order":modal==FILES?"Load project   /   replaces current work":"Import sample from Samples/");
 text(950,96,LITE,"Esc close");
 if(modal==HELP){
  const char *help[]={
  "Space   Play / pause       F2    Toggle live record        Esc   Stop and rewind",
  "Z S X D C V G B H N J M    Lower octave       Q 2 W 3 E R 5 T 6 Y 7 U    Upper octave",
  "Arrows  Cursor             [ ]   Octave                  - / +  Tempo",
  "Shift + up/down   Change pattern live      Shift + left/right   Change song step",
  "F3      Open project       F4    Save project             F5    Pattern / Song",
  "F6      Cycle MIDI ports   F7    Test active channels     F8    Song arrangement",
  directMode?"F9      Edit S1-S4 / import  F10   Cycle Synth/Drums/Off":"F9      Edit S1-S4 / import  F10   Cycle Synth/Drums/Off    F11   Fullscreen",
  "Page up/down    MIDI channel    , .   Gate rows           9 / 0  Velocity",
  "Delete  Clear note         Ctrl+Z   Undo notes            Ctrl+N   New pattern",
  "Ctrl+D  Copy pattern       Ctrl+Q   Exit                  F12   Panic",
  "Ctrl+Shift+N   New project    Ctrl+L   Pattern rows    Shift+, / .    Skip - / +",
  "Shift+Enter    Insert row     Shift+Delete   Delete row    (selected track)",
  "Drag a block. Ctrl+C/X/V copy/cut/paste. Ctrl+B duplicates. Ctrl+Shift+D doubles.",
  "Four notes per MIDI cell. Hold chords during F2 record or use Skip 0 when stopped.",
  "Ctrl+I  Bank  /  Page Up-Down instrument  /  F9 then B slices  /  P maps pads in bank",
  "Ctrl+S   Save project     Ctrl+Shift+S   Save As     Ctrl+T   Snapshot take"};
  EACH(i,COUNT(help))text(169,137+i*26,NAVY,"%s",help[i]);
 }else{
  const int begin=firstLine(),count=modal==ORDER?p.ns:fileCount;
  box(163,133,876,342,NAVY);
  if(!count)text(176,143,GOLD,"%s",modal==SAMPLES?"Copy WAV or 8SVX files to Samples/ and reopen this list.":"No matching files. Esc to return.");
  for(int i=begin;i<begin+14&&i<count;i++){
   int y=136+24*(i-begin);if(i==focusLine)box(164,y,874,23,BLUE);
   if(modal==ORDER){Step st=p.step[i];text(179,y+3,LITE,"%03d   Pattern %02X    %-26.26s    x %02d",i+1,st.pat,p.pat[st.pat].name,st.reps);}
   else text(179,y+3,LITE,"%03d   %.97s",i+1,files[i]);
  }
  if(modal==ORDER){
   text(165,486,NAVY,"Left / right  Pattern     - / +  Repeats     Insert or A  Add     Delete  Remove");
   text(165,514,NAVY,"Shift + up/down  Move     L  Loop: %-3s       Enter  Cue      Space  Play song",p.loop?"ON":"OFF");
  }else if(modal==SAMPLES)text(165,490,NAVY,"Up/down to select   Space to preview   Enter to edit   Esc to return");
  else text(165,490,NAVY,"Arrow keys to select   Enter to load   Esc to cancel");
 }
}
static void draw(void){
 box(0,0,W,H,FACE);box(3,3,W-6,24,BLUE);
 text(14,7,LITE,"PHASE 1200   /   TRACKER     %.48s",p.name);
 if(!strncasecmp(sourceFile,"Take-",5))text(659,7,GOLD,"%.9s",sourceFile);
 text(865,7,LITE,"F1 Keys     %s    %s",dev?"PCM ON ":"NO PCM ",mid<0?"FM preview":ports[midiIndex].label);
 EACH(i,COUNT(keys)){
  const char *label=i==PLAY&&playing?"Pause":i==MODE&&song?"Song":keys[i];
  int bg=i==PLAY?MINT:i==RECORD?(rec?RED:0xffc7c7):i==MODE?BLUE:i==ARRANGE?GOLD:(i==FILEBTN&&modal==FILEMENU)||(i==EDITBTN&&modal==EDITMENU)?BLUE:i==MIDI&&mid>=0?MINT:FACE;
  btn(left(i),31,widths[i],label,bg);
 }
 drawSetting(852,"Rows",rows());drawSetting(1025,"Skip",noteSkip);
 box(5,64,1190,31,NAVY);
 text(14,72,MINT,"%03d BPM   ROW %02X   P%02X %-23.23s",p.bpm,row,pat,p.pat[pat].name);
 if(song)text(410,72,GOLD,"Step %d/%d  x%d/%d %s",step+1,p.ns,pass+1,p.step[step].reps,p.loop?"Loop":"Once");
 else text(410,72,LITE,"Shift + Up/Down  Patterns");
 text(680,72,rec?0xff7681:LITE,"%s  %c%d  Oct %d  Vel %03d",rec?"REC":playing?"RUN":"---",col<4?'S':'M',col<4?col+1:col-3,octave,vel);
 if(col>=4)text(940,72,GOLD,"CH %02d  %-5s  Gate %d",p.ch[col],roles[p.role[col]],p.gate[col]);
 else {
  int id=instrument(col);
  if(p.pads[col])text(940,72,GOLD,"PADS %02d-%02d  Z S X D C V ...",id+1,id+p.sm[id].cuts);
  else text(940,72,MINT,"%02d  %.16s %d Hz",id+1,p.sm[id].name,p.sm[id].hz);
 }
 EACH(i,N){
  int x=38+96*i;int shade=i<4?MINT:GOLD;
  box(x,100,95,62,col==i?(rec?0xffb3a5:0xecf5ff):i<4?0xaacacb:0xcbbfae);
  box(x,100,95,4,shade);text(x+4,108,NAVY,"%c%d %-8.8s",i<4?'S':'M',i<4?i+1:i-3,track(i));
  if(i>=4)text(x+5,131,NAVY,"CH %02d",p.ch[i]);else {box(x+4,127,42,23,BLUE);text(x+9,131,LITE,"EDIT");}
  box(x+50,127,19,23,p.mute[i]?RED:DARK);text(x+56,131,LITE,"M");
  box(x+72,127,19,23,p.solo[i]?BLUE:DARK);text(x+78,131,LITE,"S");
  box(x+3,153,89,6,NAVY);if(sounding(i))box(x+4,154,82,4,shade);
 }
 int start=firstRow();
 EACH(j,22){
  int r=start+j,y=165+j*19;
  if(r>=rows()){box(5,y,1190,19,DARK);continue;}
  box(5,y,1190,19,r==row?BLUE:r%4?NAVY:0x142849);
  text(12,y+2,0xaaccff,"%02X",r);
  EACH(i,N){
   int x=38+96*i,sel=row==r&&i==col;Cell c=p.pat[pat].row[r][i];
   int selected=insideBlock(r,i);
   if(selected)box(x,y,96,19,0x236363);
   if(sel)box(x,y,96,19,rec?0xee6161:GOLD);
   box(x,y,1,19,i==4?0xae8159:0x344662);
   int fg=sel?NAVY:selected?LITE:!allowed(i)?0x51677e:c.note?(i<4?MINT:GOLD):r==row?0xb9cfee:0x536789;
   if(c.note){
    const char *n=&"C-C#D-D#E-F-F#G-G#A-A#B-"[2*(c.note%12)];
    int notes=countPitches(c);
    if(notes>1)text(x+9,y+2,fg,"%.2s%d +%d %02X",n,c.note/12-1,notes-1,c.vel);
    else if(i<4)text(x+9,y+2,fg,"%.2s%d %02d %02X",n,c.note/12-1,cellSlot(c,i)+1,c.vel);
    else text(x+9,y+2,fg,"%.2s%d %02X %02X",n,c.note/12-1,i+1,c.vel);
   }else text(x+9,y+2,fg,"... .. ..");
  }
 }
 blockBar();
 text(10,616,NAVY,"%.145s",msg);
 if(modal)panel();
 if(directMode){
  // Mali has no X11 cursor. Paint a pointer in tracker coordinates.
  for(int j=0;j<20&&mouseY+j<H;j++){
   int x=mouseX,y=mouseY+j,w=j<14?j*2/3+1:4;
   if(j>=14)x+=j/2-3;
   box(x,y,w+2,1,0x000000);if(j&&j!=19)box(x+1,y,w,1,0xffffff);
  }
#ifdef PHASE_CONSOLE
  displayFrame();
#else
  if(SDL_UpdateTexture(pixels,NULL,screen->pixels,screen->pitch)||SDL_RenderCopy(present,pixels,NULL,NULL)){
   if(!presentError)fprintf(stderr,"Present: %s\n",SDL_GetError());
   presentError=1;
  }else SDL_RenderPresent(present);
 }else{
  SDL_Surface *dest=SDL_GetWindowSurface(win);
  if(dest){SDL_BlitScaled(screen,NULL,dest,NULL);SDL_UpdateWindowSurface(win);}
#endif
 }
 dirty=0;
}
static void action(int a){
 dirty=1;
 switch(a){
 case ALLCELLS:case CUTBLOCK:case COPYBLOCK:case PASTEBLOCK:case DUPBLOCK:case DOUBLEPAT:case CLEARBLOCK:blockEdit(a);break;
 case FILEBTN:case EDITBTN:modal=a==FILEBTN?FILEMENU:EDITMENU;menuPos=0;break;
 case NEWPROJECT:stop();draftName[0]=0;keepKit=0;createChoice=2;modal=CREATE;break;
 case LENGTH:case SKIPROWS:beginSetting(a==LENGTH?SETROWS:SETSKIP);break;
 case INSERTROW:case DELETEROW:shiftTrack(a==INSERTROW);break;
 case UNDO:if(undoCount){stop();Undo *u=&undo[--undoCount];p.pat[u->id]=u->data;go(0,u->id);status("Restored pattern %02X.",pat);}break;
 case PLAY:if(playing)stop();else start();break;
 case RECORD:
  if(rec){rec=0;recPat=-1;EACH(i,VOICES)if(voices[i].key)releaseVoice(i);status("Take ended. F4 saves this project.");}
  else {if(!playing)start();rec=1;recPat=-1;status("LIVE RECORD   Z-M / Q-U play   F2 ends the take   Arrows change track");}break;
 case STOP:stop();row=0;if(song)go(1,0);status("Stopped.");break;
 case MODE:go(!song,song?pat:0);break;
 case PREV:case NEXT:go(0,pat+(a==PREV?-1:1));break;
 case COPY:case NEW:{
  if(p.np>=NP){status("Pattern limit reached.");break;}
  int k=p.np++;if(a==COPY)p.pat[k]=p.pat[pat];else p.pat[k].rows=rows();
  snprintf(p.pat[k].name,64,"Pattern %02X",k);go(0,k);
  status("Pattern %02X created. F8 then A to add it to the song.",k);break;}
 case ARRANGE:stop();modal=ORDER;focusLine=step;break;
 case OPEN:
  stop();
  if(edited()){opening=1;exitFrom=0;exitChoice=2;modal=EXIT;}
  else browse(FILES);
  break;
 case SAVE:case SAVEAS:requestSave(a==SAVEAS,0);break;
 case TAKE:saveTake();break;
 case MIDI:chooseMidi();break;
 case TEST:stop();if(mid<0)status("Select MIDI with F6 first.");else{testing=1;probe=4;probeAt=now;}break;
 case HELPBTN:stop();modal=HELP;break;
 case QUIT:
  if(modal==EXIT)break;
  opening=0;
  if(modal==SLICER){status("Finish adding pads or press Esc to go back before exiting.");break;}
  if(modal>=FILEMENU)modal=0;
  stop();hushPreview();ed.drag=0;exitFrom=modal;exitChoice=2;modal=EXIT;break;
 }
}
static void modalKey(SDL_Keycode k,int shift){
 dirty=1;
 if(modal>=FILEMENU){projectKey(k,shift);return;}
 if(modal==EXIT){exitKey(k,shift);return;}
 if(modal==BANK){bankKey(k);return;}
 if(modal==SLICER){sliceKey(k,shift);return;}
 if(modal==EDITOR){editorKey(k,shift);return;}
 if(modal==SAMPLES){
  hushPreview();
  if(k==SDLK_ESCAPE){modal=ed.src.pcm?EDITOR:BANK;return;}
  if(k==SDLK_SPACE||k==SDLK_RETURN){importChoice(k==SDLK_SPACE);return;}
 }
 if(k==SDLK_ESCAPE){modal=0;return;}
 if(modal==HELP){modal=0;return;}
 int count=modal==ORDER?p.ns:fileCount;
 if(!count)return;
 if(k==SDLK_UP||k==SDLK_DOWN||k==SDLK_PAGEUP||k==SDLK_PAGEDOWN){
  int dest=clamp(focusLine+(k==SDLK_UP?-1:k==SDLK_DOWN?1:k==SDLK_PAGEUP?-12:12),0,count-1);
  if(shift&&modal==ORDER){Step temp=p.step[dest];p.step[dest]=p.step[focusLine];p.step[focusLine]=temp;}
  focusLine=dest;
 }else if(modal==ORDER){
  Step *st=&p.step[focusLine];
  if(k==SDLK_LEFT||k==SDLK_RIGHT)st->pat=wrap(st->pat+(k==SDLK_LEFT?-1:1),p.np);
  if(k==SDLK_EQUALS||k==SDLK_PLUS||k==SDLK_MINUS)st->reps=clamp(st->reps+(k==SDLK_MINUS?-1:1),1,64);
  if((k==SDLK_INSERT||k==SDLK_a)&&p.ns<NS){
   memmove(st+2,st+1,(p.ns-focusLine-1)*sizeof *st);p.ns++;p.step[++focusLine]=(Step){pat,1};
  }
  if((k==SDLK_DELETE||k==SDLK_BACKSPACE)&&p.ns>1){
   memmove(st,st+1,(p.ns-focusLine-1)*sizeof *st);p.ns--;focusLine=clamp(focusLine,0,p.ns-1);
  }
  if(k==SDLK_l)p.loop=!p.loop;
  if(k==SDLK_RETURN||k==SDLK_SPACE){modal=0;row=0;go(1,k==SDLK_SPACE?0:focusLine);if(k==SDLK_SPACE)start();return;}
 }else if(k==SDLK_RETURN){
  modal=0;load(files[focusLine]);
 }
 if(song&&modal==ORDER){step=clamp(step,0,p.ns-1);pass=0;pat=p.step[step].pat;row%=rows();}
}
static void changeCh(int i,int delta){
 if(i<4)return;
 off(i);p.ch[i]=1+wrap(p.ch[i]-1+delta,16);status("M%d > MIDI channel %d",i-3,p.ch[i]);
}
static void keydown(SDL_Keysym key,int repeat){
 SDL_Keycode k=key.sym;int shift=key.mod&KMOD_SHIFT;
 dirty=1;
 if(repeat&&k!=SDLK_UP&&k!=SDLK_DOWN&&k!=SDLK_LEFT&&k!=SDLK_RIGHT&&k!=SDLK_MINUS&&k!=SDLK_EQUALS)return;
 if((key.mod&KMOD_CTRL)&&k==SDLK_q){action(QUIT);return;}
 if(modal){modalKey(k,shift);return;}
 if(key.mod&KMOD_CTRL){
  if(k==SDLK_i)openBank();
  if(k==SDLK_s)action(shift?SAVEAS:SAVE);
  if(k=='t')action(TAKE);
  if(k=='a')action(ALLCELLS);
  if(k=='c')action(COPYBLOCK);
  if(k=='x')action(CUTBLOCK);
  if(k=='v')action(PASTEBLOCK);
  if(k=='b')action(DUPBLOCK);
  if(k==SDLK_d)action(shift?DOUBLEPAT:COPY);
  if(k==SDLK_n)action(shift?NEWPROJECT:NEW);
  if(k==SDLK_l)action(LENGTH);
  if(k==SDLK_f)action(FILEBTN);
  if(k==SDLK_z)action(UNDO);
  return;
 }
 if(shift&&(k==SDLK_RETURN||k==SDLK_KP_ENTER)){action(INSERTROW);return;}
 if(shift&&k==SDLK_DELETE){action(DELETEROW);return;}
 if(shift&&(k==SDLK_COMMA||k==SDLK_PERIOD)){setSkip(noteSkip+(k==SDLK_COMMA?-1:1));return;}
 if(k==SDLK_UP||k==SDLK_DOWN||k==SDLK_LEFT||k==SDLK_RIGHT){
  clearBlock();int d=(k==SDLK_UP||k==SDLK_LEFT)?-1:1,vertical=k==SDLK_UP||k==SDLK_DOWN;
  if(shift){if(!repeat)go(!vertical,(vertical?pat:step)+d);}
  else if(!vertical)col=wrap(col+d,N);
  else if(!playing)row=wrap(row+d,rows());
  return;
 }
 if(k>=SDLK_F1&&k<=SDLK_F8){int acts[]={HELPBTN,RECORD,OPEN,SAVE,MODE,MIDI,TEST,ARRANGE};action(acts[k-SDLK_F1]);return;}
 switch(k){
 case SDLK_F9:editSlot();if(shift&&modal==EDITOR)editorKey(SDLK_i,0);break;
 case SDLK_F10:if(col>=4){off(col);p.role[col]=(p.role[col]+1)%3;}break;
#ifndef PHASE_CONSOLE
 case SDLK_F11:if(!directMode)SDL_SetWindowFullscreen(win,(SDL_GetWindowFlags(win)&SDL_WINDOW_FULLSCREEN)?0:SDL_WINDOW_FULLSCREEN_DESKTOP);break;
#endif
 case SDLK_ESCAPE:case SDLK_F12:clearBlock();action(STOP);break;
 case SDLK_SPACE:action(PLAY);break;
 case SDLK_PAGEUP:case SDLK_PAGEDOWN:
  if(col<4)cycleInstrument(k==SDLK_PAGEUP?1:-1);else changeCh(col,k==SDLK_PAGEUP?1:-1);break;
 case SDLK_LEFTBRACKET:case SDLK_RIGHTBRACKET:octave=clamp(octave+(k==SDLK_LEFTBRACKET?-1:1),0,6);break;
 case SDLK_9:case SDLK_0:vel=clamp(vel+(k==SDLK_9?-5:5),1,127);break;
 case SDLK_COMMA:case SDLK_PERIOD:if(col>=4){
   int g=p.gate[col]+(k==SDLK_COMMA?-1:1);
   if(g==5||g==7)g+=k==SDLK_COMMA?-1:1;
   p.gate[col]=clamp(g,1,8);
  }break;
 case SDLK_PLUS:case SDLK_EQUALS:case SDLK_MINUS:p.bpm=clamp(p.bpm+(k==SDLK_MINUS?-1:1),40,240);break;
 case SDLK_DELETE:case SDLK_BACKSPACE:if(mark.active){action(CLEARBLOCK);break;}off(col);snap(pat);p.pat[pat].row[row][col]=(Cell){0};break;
 default:{
   const char *map=noteKeys;const char *found=k>0&&k<128?strchr(map,k):NULL;
   if(found)enter(k,found-map);
  }
 }
}
static void click(int x,int y,int button,int clicks){
 dirty=1;
 if(modal){
  if(modal>=FILEMENU){if(button==SDL_BUTTON_LEFT)projectClick(x,y);return;}
  if(modal==EXIT){
   if(button==SDL_BUTTON_LEFT&&y>=EXIT_Y&&y<EXIT_Y+28){
    EACH(i,COUNT(exitButtons))if(x>=exitButtons[i].x&&x<exitButtons[i].x+exitButtons[i].w){
     modalKey(exitButtons[i].key,0);break;
    }
   }
   return;
  }
  if(modal==BANK){bankClick(x,y,clicks);return;}
  if(modal==SLICER){sliceClick(x,y);return;}
  if(modal==EDITOR){editorClick(x,y,clicks);return;}
  if(y>=92&&y<120&&x>935){modalKey(SDLK_ESCAPE,0);return;}
  if(modal==HELP){modal=0;return;}
  if(y>=136&&y<472&&x>=164&&x<1038){
   int idx=firstLine()+(y-136)/24;
   if(idx<(modal==ORDER?p.ns:fileCount)){focusLine=idx;if(clicks>=2)modalKey(SDLK_RETURN,0);}
  }
  return;
 }
 if(y>=31&&y<59){if(x>=852){settingClick(x);return;}EACH(i,COUNT(keys))if(x>=left(i)&&x<left(i)+widths[i]){action(i);break;}return;}
 if(y>=585&&y<613){
  if(col<4&&!mark.active&&x>=714&&x<854){openBank();return;}
  EACH(t,COUNT(tools))if(x>=tools[t].x&&x<tools[t].x+tools[t].w){action(tools[t].id);return;}
 }
 if(x>=5&&x<38&&y>=165&&y<583&&!playing){
  int dest=firstRow()+(y-165)/19;if(dest<rows())blockStart(dest,0,1);return;
 }
 if(x<38||x>=1190)return;
 int i=(x-38)/96,dx=(x-38)%96;
 if(y>=100&&y<162){
  clearBlock();col=i;
  if(i<4&&y<126&&clicks>=2){openBank();return;}
  if(y>=126&&y<=153){
   if(dx>=72)p.solo[i]^=1;else if(dx>=50)p.mute[i]^=1;else if(i<4)editSlot();else changeCh(i,button==SDL_BUTTON_RIGHT?-1:1);
   EACH(j,N)if(!allowed(j))off(j);
  }
 }else if(y>=165&&y<583){
  int dest=firstRow()+(y-165)/19;if(dest>=rows())return;
  col=i;if(!playing){blockStart(dest,i,0);Cell c=p.pat[pat].row[row][i];if(c.note)playCell(i,c,0,1);}
 }
}
static int selftest(void);
#ifndef PHASE_CONSOLE
static void snapshot(const char *name){SDL_SaveBMP(screen,name);}
int main(int argc,char **argv){
 int test=argc>1&&!strcmp(argv[1],"--selftest");
 if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_TIMER)){fprintf(stderr,"Video: %s\n",SDL_GetError());return 2;}
 directMode=getenv("PHASE_DIRECT")!=NULL;
 if(!directMode)SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION,"0");
 else {
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"0");
  if(!test){
   SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);
   SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,2);
   SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);
  }
 }
 SDL_DisplayMode dm={0};SDL_GetCurrentDisplayMode(0,&dm);
 if(directMode&&!test){
  win=SDL_CreateWindow("PHASE 1200",0,0,dm.w>0?dm.w:1280,dm.h>0?dm.h:720,
                       SDL_WINDOW_OPENGL|SDL_WINDOW_FULLSCREEN_DESKTOP|SDL_WINDOW_SHOWN);
 }else win=SDL_CreateWindow("PHASE 1200",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,
  test?W:clamp(dm.w-16,640,W),test?H:clamp(dm.h-80,360,H),SDL_WINDOW_RESIZABLE|(test?SDL_WINDOW_HIDDEN:0));
 screen=SDL_CreateRGBSurface(0,W,H,32,0xff0000,0xff00,0xff,0);
 if(!win||!screen||(!directMode&&!SDL_GetWindowSurface(win))){fprintf(stderr,"Window: %s\n",SDL_GetError());return 3;}
 if(directMode){
  SDL_ShowCursor(SDL_DISABLE);
  present=SDL_CreateRenderer(win,-1,test?SDL_RENDERER_SOFTWARE:SDL_RENDERER_ACCELERATED);
  if(present)pixels=SDL_CreateTexture(present,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,W,H);
  if(!pixels||SDL_SetTextureBlendMode(pixels,SDL_BLENDMODE_NONE)){fprintf(stderr,"Direct view: %s\n",SDL_GetError());return 5;}
  SDL_RendererInfo info={0};SDL_GetRendererInfo(present,&info);
  fprintf(stderr,"Direct display %dx%d renderer=%s\n",dm.w,dm.h,info.name?info.name:"unknown");
 }
 EACH(i,4096)wave[i]=sinf(i*6.28318530718f/4096);
 if(!load("First Light.phase.json")){fprintf(stderr,"%s\n",msg);return 4;}
 SDL_AudioSpec desired={0};desired.freq=RATE;desired.format=AUDIO_S16SYS;desired.channels=2;desired.samples=512;desired.callback=mixer;
 if(!SDL_InitSubSystem(SDL_INIT_AUDIO))dev=SDL_OpenAudioDevice(NULL,0,&desired,NULL,0);
 if(!dev){fprintf(stderr,"PCM: %s\n",SDL_GetError());status("Audio unavailable: %.110s",SDL_GetError());}
 else if(!test)SDL_PauseAudioDevice(dev,0);
 fprintf(stderr,"PHASE 1200 video=%s audio=%s\n",SDL_GetCurrentVideoDriver(),dev?SDL_GetCurrentAudioDriver():"unavailable");
 int result=0;
 if(test){result=selftest();quit=1;}
 Uint32 lastDraw=0;
 while(!quit){
  now=SDL_GetTicks();tick();
  SDL_Event e;
  while(!quit&&SDL_PollEvent(&e)){
   if(e.type==SDL_QUIT)action(QUIT);
   if(e.type==SDL_KEYDOWN)keydown(e.key.keysym,e.key.repeat);
   if(e.type==SDL_KEYUP)keyUp(e.key.keysym.sym);
   if(e.type==SDL_DROPFILE){
    if(e.drop.file&&(!modal||modal==EDITOR||modal==SAMPLES))importPath(e.drop.file,0);
    SDL_free(e.drop.file);dirty=1;
   }
   if(e.type==SDL_MOUSEBUTTONUP){ed.drag=0;blockEnd();}
   if(e.type==SDL_MOUSEMOTION&&(directMode||mark.drag||ed.drag)){
    int w,h;SDL_GetWindowSize(win,&w,&h);
    if(w>0&&h>0){
     mouseX=clamp(e.motion.x*W/w,0,W-1);mouseY=clamp(e.motion.y*H/h,0,H-1);
     if(mark.drag)blockMove(mouseX,mouseY);
     if(ed.drag&&modal==EDITOR)dragSelection(mouseX);
     if(ed.drag&&modal==SLICER)dragCut(mouseX);
     if(directMode)dirty=1;
    }
   }
   if(e.type==SDL_MOUSEBUTTONDOWN){
    int w,h;SDL_GetWindowSize(win,&w,&h);
    if(w>0&&h>0)click(e.button.x*W/w,e.button.y*H/h,e.button.button,e.button.clicks);
   }
   if(e.type==SDL_WINDOWEVENT){
    dirty=1;if(e.window.event==SDL_WINDOWEVENT_FOCUS_LOST){blockEnd();stop();ed.drag=0;hushPreview();}
   }
  }
  if(dirty&&SDL_GetTicks()-lastDraw>=16){draw();lastDraw=SDL_GetTicks();}
  SDL_Delay(2);
 }
 stop();closeEditor();disconnectMidi();if(dev)SDL_CloseAudioDevice(dev);dispose(&p);SDL_FreeSurface(screen);if(pixels)SDL_DestroyTexture(pixels);if(present)SDL_DestroyRenderer(present);SDL_DestroyWindow(win);SDL_Quit();
 if(directMode&&!test)sync();
 return result;
}
#endif
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 8;}}while(0)
static int selftest(void){
 u8 packet[4];usbNote(packet,0x97,60,92);CHECK(!memcmp(packet,(u8[]){9,151,60,92},4));
 usbNote(packet,0x87,60,0);CHECK(!memcmp(packet,(u8[]){8,135,60,0},4));
 CHECK(dev);browse(FILES);CHECK(fileCount>=2);modal=0;CHECK(p.bpm==116&&p.pat[0].row[0][0].note==48);
 draw();CHECK(!presentError);snapshot("preview.bmp");
 int16_t pcm[4096];start();mixer(NULL,(u8*)pcm,sizeof pcm);
 int active=0;EACH(i,4096)active+=pcm[i]!=0;CHECK(active>1000);
 stop();CHECK(load("First Light - Arrangement.phase.json"));CHECK(song&&p.np==4&&p.ns==5);
 int expected[]={0,1,1,2,1,1,3};
 start();EACH(i,224){CHECK(playing&&row==i%32&&pat==expected[i/32]);now=next;tick();}CHECK(!playing);
 go(0,0);col=11;p.solo[11]=1;action(RECORD);int pipes[2];CHECK(!pipe(pipes));mid=pipes[1];midiIndex=0;
 enter('z',0);CHECK(voices[11].hw);now=next;tick();action(NEXT);CHECK(playing&&rec&&row==1&&pat==1);now=next;tick();off(11);
 u8 bytes[6];CHECK(read(pipes[0],bytes,6)==6&&bytes[0]==151&&bytes[1]==48&&bytes[3]==135);
 CHECK(p.pat[0].row[0][11].len==2);
 disconnectMidi();close(pipes[0]);stop();
 CHECK(saveTake());CHECK(load(saved));CHECK(p.pat[0].row[0][11].len==2);CHECK(!remove(saved));
 modal=ORDER;draw();modal=0;
 // 10 ms of stereo 24-bit PCM at 48 kHz. Average left +0.75 and right -0.25.
 u8 fixture[44+480*6]={0};memcpy(fixture,"RIFF",4);put32(fixture+4,sizeof fixture-8);
 memcpy(fixture+8,"WAVEfmt ",8);put32(fixture+16,16);fixture[20]=1;fixture[22]=2;
 put32(fixture+24,48000);put32(fixture+28,48000*6);fixture[32]=6;fixture[34]=24;
 memcpy(fixture+36,"data",4);put32(fixture+40,480*6);
 EACH(i,480){fixture[46+6*i]=96;fixture[49+6*i]=224;}
 Sample probeWav={0};CHECK(!decodeWav(fixture,sizeof fixture-1,&probeWav));
 CHECK(decodeWav(fixture,sizeof fixture,&probeWav));CHECK(probeWav.size==166);
 EACH(i,probeWav.size)CHECK(probeWav.pcm[i]==32);
 free(probeWav.pcm);
 col=0;int size=p.sm[0].size;
 click(46,132,SDL_BUTTON_LEFT,1);CHECK(modal==EDITOR);
 editorClick(WX+WW/4,WY+2,1);dragSelection(WX+3*WW/4);
 int n=ed.last-ed.first;CHECK(n>0&&n<size);
 editorKey(SDLK_n,0);editorKey(SDLK_g,0);draw();snapshot("editor.bmp");
 editorKey(SDLK_SPACE,0);CHECK(ed.preview&&ed.preview[n-1]==0);
 editorKey(SDLK_ESCAPE,0);CHECK(!ed.preview&&p.sm[0].size==size&&!modal);
 editSlot();ed.first=3;editorKey(SDLK_r,0);editorKey(SDLK_z,0);
 char wav[80];int8_t *cut=renderSelection();CHECK(cut&&cut[0]==p.sm[0].pcm[size-1]);
 CHECK(exportWav(cut,size-3,ed.src.hz,wav));free(cut);
 editorKey(SDLK_RETURN,0);CHECK(p.sm[0].size==size-3);
 editSlot();editorKey(SDLK_i,0);CHECK(modal==SAMPLES&&fileCount);
 EACH(i,fileCount)if(!strcmp(files[i],wav+8))focusLine=i;
 modalKey(SDLK_SPACE,0);CHECK(ed.preview&&modal==SAMPLES);modalKey(SDLK_RETURN,0);
 CHECK(modal==EDITOR&&ed.src.size==size-3&&!memcmp(p.sm[0].pcm,ed.src.pcm,size-3));CHECK(!remove(wav));
 SDL_Keysym ctrlQ={.sym=SDLK_q,.mod=KMOD_CTRL};
 ed.first=1;keydown(ctrlQ,0);keydown(ctrlQ,0);CHECK(modal==EXIT&&!quit);
 click(830,EXIT_Y+10,SDL_BUTTON_LEFT,1);CHECK(modal==EDITOR&&ed.src.pcm&&ed.first==1);
 keydown(ctrlQ,0);modalKey(SDLK_s,0);CHECK(modal==SAVEFORM&&!quit);
 snprintf(saveName,sizeof saveName,"Exit test %d",(int)getpid());modalKey(SDLK_RETURN,0);CHECK(quit);quit=0;
 CHECK(load(saved));CHECK(p.sm[0].size==size-4);
 start();click(left(FILEBTN)+4,40,SDL_BUTTON_LEFT,1);click(34,63+5*28+10,SDL_BUTTON_LEFT,1);CHECK(!playing&&modal==EXIT);
 draw();snapshot("exit.bmp");modalKey(SDLK_RETURN,0);CHECK(!modal&&!quit);
 action(QUIT);modalKey(SDLK_TAB,0);modalKey(SDLK_RETURN,0);CHECK(quit);quit=0;
 CHECK(load(saved));
 action(QUIT);click(510,EXIT_Y+10,SDL_BUTTON_LEFT,1);CHECK(!quit&&modal==EXIT);
 click(560,EXIT_Y+10,SDL_BUTTON_LEFT,1);CHECK(quit);
 quit=modal=0;
 click(12,40,SDL_BUTTON_LEFT,1);CHECK(modal==FILEMENU);draw();snapshot("file-menu.bmp");
 click(22,77,SDL_BUTTON_LEFT,1);CHECK(modal==CREATE);draw();snapshot("new-project.bmp");
 modalKey(SDLK_RETURN,0);CHECK(!modal&&p.ns==5);
 int8_t *kit=p.sm[0].pcm;
 keydown((SDL_Keysym){.sym=SDLK_n,.mod=KMOD_CTRL|KMOD_SHIFT},0);CHECK(modal==CREATE);
 modalKey(SDLK_UP,0);modalKey(SDLK_TAB,0);modalKey(SDLK_RETURN,0);
 CHECK(!modal&&p.sm[0].pcm==kit&&p.np==1&&p.ns==1&&p.bpm==120&&!song&&rows()==32);
 char previous[260];strcpy(previous,saved);
 action(NEWPROJECT);modalKey('j',1);modalKey('1',0);click(515,390,SDL_BUTTON_LEFT,1);
 CHECK(!modal&&!strcmp(p.name,"J1")&&p.sm[0].size==256&&p.sm[0].pcm[0]==0&&!undoCount);
 click(1090,43,SDL_BUTTON_LEFT,1);CHECK(modal==SETSKIP);modalKey('4',0);modalKey(SDLK_RETURN,0);
 CHECK(noteSkip==4);row=30;enter('z',0);CHECK(row==2);off(0);
 setSkip(0);enter('z',2);CHECK(row==2);off(0);setSkip(1);
 keydown((SDL_Keysym){.sym=SDLK_l,.mod=KMOD_CTRL},0);CHECK(modal==SETROWS);
 modalKey('1',0);modalKey('2',0);modalKey('8',0);modalKey(SDLK_RETURN,0);CHECK(rows()==128);
 row=127;enter('x',2);off(0);CHECK(!row);
 p.pat[0].row[2][1]=(Cell){39,100,2};
 row=2;keydown((SDL_Keysym){.sym=SDLK_RETURN,.mod=KMOD_SHIFT},0);
 CHECK(!p.pat[0].row[2][0].note&&p.pat[0].row[3][0].note==50&&p.pat[0].row[2][1].note==39);
 keydown((SDL_Keysym){.sym=SDLK_DELETE,.mod=KMOD_SHIFT},0);
 CHECK(p.pat[0].row[2][0].note==50&&p.pat[0].row[127][0].note==50);
 action(UNDO);CHECK(!p.pat[0].row[2][0].note);action(UNDO);CHECK(p.pat[0].row[127][0].note==50);
 setRows(0,7);action(COPY);CHECK(rows()==7);setRows(1,13);p.ns=2;p.step[1]=(Step){1,1};p.loop=0;
 go(1,0);CHECK(saveTake());CHECK(load(saved));CHECK(!remove(saved));CHECK(!remove(previous));
 CHECK(rows()==7&&p.pat[1].rows==13&&p.pat[0].row[127][0].note==50);
 start();EACH(i,20){CHECK(playing&&pat==(i>=7));now=next;tick();}CHECK(!playing);
 go(1,0);row=6;setSkip(4);action(RECORD);now=next-1;enter('z',0);CHECK(row==6&&p.pat[1].row[0][0].note==48);
 now=next;tick();CHECK(pat==1&&row==0);stop();setSkip(1);
 setRows(0,128);go(0,0);CHECK(rows()==128&&p.pat[0].row[127][0].note==50);
 CHECK(load("First Light.phase.json"));CHECK(rows()==32);draw();snapshot("new-toolbar.bmp");
 // Live chord in one tracker cell. Check the actual MIDI stream and separate releases.
 action(NEWPROJECT);createProject(1);setRows(0,16);col=4;now=0;
 int chordpipe[2];CHECK(!pipe(chordpipe));mid=chordpipe[1];midiIndex=0;
 action(RECORD);enter('z',0);enter('c',4);enter('b',7);enter('m',11);enter('q',12);
 CHECK(countPitches(p.pat[0].row[0][4])==4);
 now=next;tick();keyUp('z');CHECK(!heldPitch(4,48)&&heldPitch(4,52));
 now=next;tick();keyUp('c');now=next;tick();keyUp('b');now=next;tick();keyUp('m');
 CHECK(!sounding(4));stop();
 Cell *chord=&p.pat[0].row[0][4];
 EACH(i,4)CHECK(pitch(*chord,i).len==i+1);
 row=0;start();EACH(i,4){CHECK(sounding(4));now=next;tick();}CHECK(!sounding(4));
 stop();disconnectMidi();
 u8 stream[49];CHECK(read(chordpipe[0],stream,sizeof stream)==48);close(chordpipe[0]);
 EACH(i,16){CHECK(stream[i*3]==(i%8<4?0x90:0x80));CHECK(stream[i*3+1]==pitch(*chord,i%4).note);}
 CHECK(saveTake());CHECK(load(saved));CHECK(!remove(saved));
 CHECK(countPitches(*chord)==4&&pitch(*chord,3).len==4);
 // A staggered chord (different rows) must survive project serialization.
 col=5;row=1;action(RECORD);enter('z',0);now=next;tick();enter('c',4);
 now=next;tick();keyUp('z');now=next;tick();keyUp('c');stop();
 CHECK(saveTake());CHECK(load(saved));CHECK(!remove(saved));row=1;start();now=next;tick();
 CHECK(voices[5].on&&voices[5+N].on);stop();
 // The anchored mouse selection must not scroll when the cursor moves.
 p.pat[0].row[0][0]=(Cell){48,99,0};p.pat[0].row[4][1]=(Cell){53,75,1};
 click(535,595,SDL_BUTTON_LEFT,1);CHECK(rows()==32&&row==0&&countPitches(p.pat[0].row[16][4])==4);
 click(16,170,SDL_BUTTON_LEFT,1);blockMove(15,170+15*19);blockEnd();
 CHECK(mark.top==0&&mark.bottom==15&&mark.left==0&&mark.right==11);
 draw();snapshot("block.bmp");
 action(COPYBLOCK);action(CUTBLOCK);CHECK(!chord->note&&clipH==16&&clipW==N);
 action(PASTEBLOCK);CHECK(chord->note==48);
 clearBlock();row=16;col=4;keydown((SDL_Keysym){.sym=SDLK_DELETE},0);
 CHECK(!p.pat[0].row[16][4].note&&countPitches(*chord)==4);
 action(UNDO);CHECK(countPitches(p.pat[0].row[16][4])==4);
 click(44,170,SDL_BUTTON_LEFT,1);blockMove(150,170+7*19);blockEnd();
 CHECK(mark.right==1&&mark.bottom==7);action(DUPBLOCK);
 CHECK(p.pat[0].row[8][0].note==48&&p.pat[0].row[12][1].note==53&&mark.top==8);
 action(DOUBLEPAT);action(DOUBLEPAT);CHECK(rows()==128);
 action(DOUBLEPAT);CHECK(rows()==128);action(UNDO);CHECK(rows()==64);
 action(UNDO);CHECK(rows()==32);action(UNDO);CHECK(!p.pat[0].row[8][0].note);
 clearBlock();row=1;col=5;action(COPYBLOCK);col=0;row=7;action(PASTEBLOCK);
 CHECK(p.pat[0].row[7][0].note&&!p.pat[0].row[7][0].poly);
 CHECK(saveTake()&&load(saved)&&!remove(saved));
 CHECK(load("First Light.phase.json"));
 CHECK(protectedFile(sourceFile)&&!edited());
 keydown((SDL_Keysym){.sym=SDLK_s,.mod=KMOD_CTRL},0);CHECK(modal==SAVEFORM);
 draw();snapshot("save-as.bmp");
 strcpy(saveName,"First Light");modalKey(SDLK_RETURN,0);CHECK(modal==SAVEFORM);
 modalKey(SDLK_ESCAPE,0);CHECK(!modal&&!edited());
 action(SAVE);modalKey('j',1);modalKey('a',0);modalKey('m',0);
 CHECK(!strcmp(saveName,"Jam"));snprintf(saveName,sizeof saveName,"Jam test %d",(int)getpid());
 click(425,401,SDL_BUTTON_LEFT,1);CHECK(!modal&&!edited()&&!protectedFile(sourceFile));
 char working[260],copy[260],take[260];strcpy(working,saved);
 p.bpm=127;CHECK(edited());action(OPEN);CHECK(opening&&modal==EXIT);modalKey(SDLK_ESCAPE,0);CHECK(!modal&&edited());
 action(SAVE);CHECK(!strcmp(working,saved)&&!edited());CHECK(load(working)&&p.bpm==127);
 keydown((SDL_Keysym){.sym='t',.mod=KMOD_CTRL},0);
 strcpy(take,saved);CHECK(protectedFile(take)&&!strcmp(working,sourceFile));
 p.bpm=133;action(SAVE);CHECK(load(take)&&p.bpm==127);
 action(SAVE);CHECK(modal==SAVEFORM);modalKey(SDLK_ESCAPE,0);
 CHECK(load(working)&&p.bpm==133);
 keydown((SDL_Keysym){.sym=SDLK_s,.mod=KMOD_CTRL|KMOD_SHIFT},0);CHECK(modal==SAVEFORM);
 snprintf(saveName,sizeof saveName,"Jam test %d",(int)getpid());modalKey(SDLK_RETURN,0);
 CHECK(modal==SAVEFORM&&!strcmp(working,sourceFile));
 snprintf(saveName,sizeof saveName,"Remix test %d",(int)getpid());modalKey(SDLK_RETURN,0);
 strcpy(copy,saved);CHECK(!modal&&strcmp(working,copy)&&!strcmp(sourceFile,copy));
 p.bpm=145;action(SAVE);CHECK(load(working)&&p.bpm==133);CHECK(load(copy)&&p.bpm==145);
 // A different writer changed this project. Even Save & Exit must not replace it.
 FILE *other=fopen(copy,"ab");CHECK(other);fputc(' ',other);CHECK(!fclose(other));
 p.bpm=148;action(QUIT);modalKey(SDLK_s,0);CHECK(!quit&&edited()&&strstr(msg,"changed"));
 CHECK(load(copy)&&p.bpm==145);
 CHECK(!remove(copy)&&!remove(take)&&!remove(working));
 CHECK(load("First Light.phase.json"));
 // Old projects use their track's original sample until another is assigned.
 CHECK(!p.pick[0]&&p.np==1);
 int8_t *source=p.sm[0].pcm;int original=p.sm[0].size;
 keydown((SDL_Keysym){.sym=SDLK_F9},0);click(380,535,SDL_BUTTON_LEFT,1);
 CHECK(modal==SLICER&&slices.n==16);draw();snapshot("slicer.bmp");
 modalKey('4',0);CHECK(slices.n==4);modalKey('8',0);CHECK(slices.n==8);
 modalKey(SDLK_ESCAPE,0);CHECK(modal==EDITOR&&!p.sm[4].pcm&&!slices.pcm);
 modalKey('b',0);int boundary=slices.pos[1];click(cutX(1),234,SDL_BUTTON_LEFT,1);CHECK(ed.drag);
 dragCut(cutX(1)+8);ed.drag=0;CHECK(slices.pos[1]>boundary);
 modalKey('s',0);CHECK(ed.preview&&slices.sel==1&&ed.preview[0]==source[slices.pos[1]]);
 modalKey(SDLK_TAB,0);modalKey('p',0);
 CHECK(!modal&&p.np==2&&pat==1&&rows()==32&&p.sm[0].pcm==source&&p.pads[0]);
 int off0=0;
 EACH(i,16){
  Sample *slice=p.sm+i+4;
  CHECK(slice->pcm&&!memcmp(slice->pcm,source+off0,slice->size));
  off0+=slice->size;Cell c=p.pat[1].row[2*i][0];CHECK(c.inst==5+i&&c.note==48);
  playCell(0,c,0,0);CHECK(tones[0].pcm==slice->pcm);
 }
 CHECK(off0==original);stop();
 keydown((SDL_Keysym){.sym=SDLK_i,.mod=KMOD_CTRL},0);CHECK(modal==BANK);
 draw();snapshot("bank.bmp");modalKey(SDLK_DELETE,0);CHECK(!confirmFree&&p.sm[4].pcm);
 modalKey(SDLK_DOWN,0);modalKey(SDLK_RETURN,0);CHECK(instrument(0)==5&&!p.pads[0]);
 row=1;enter('d',3);CHECK(p.pat[1].row[1][0].inst==6&&p.pat[1].row[1][0].note==51);
 click(762,596,SDL_BUTTON_LEFT,1);CHECK(modal==BANK);modalKey('p',0);CHECK(p.pads[0]);
 row=3;action(RECORD);enter('3',15);stop();CHECK(p.pat[1].row[3][0].inst==20&&p.pat[1].row[3][0].note==48);
 action(COPYBLOCK);col=2;action(PASTEBLOCK);CHECK(p.pat[1].row[3][2].inst==20);
 clearBlock();col=0;draw();snapshot("pads.bmp");
 CHECK(saveTake()&&load(saved)&&!remove(saved));CHECK(p.pads[0]&&pat==1&&p.sm[4].cuts==16);
 EACH(i,16)CHECK(p.pat[1].row[2*i][0].inst==5+i);
 CHECK(p.pat[1].row[3][2].inst==20);playCell(2,p.pat[1].row[3][2],0,0);CHECK(tones[2].pcm==p.sm[19].pcm);
 stop();playCell(0,p.pat[0].row[0][0],0,0);CHECK(tones[0].pcm==p.sm[0].pcm);
 openBank();bankPos=63;bankKey('i');CHECK(modal==SAMPLES);modalKey(SDLK_ESCAPE,0);CHECK(modal==BANK);
 bankKey(SDLK_ESCAPE);CHECK(!fromBank&&!modal);
 chooseInstrument(0,0);editSlot();modalKey('b',0);modalKey('4',0);modalKey(SDLK_RETURN,0);
 CHECK(!modal&&instrument(0)==20&&p.sm[20].cuts==4&&p.np==2);
 openBank();bankKey(SDLK_DELETE);CHECK(confirmFree);bankKey(SDLK_DELETE);CHECK(!p.sm[20].pcm&&!p.pads[0]);
 modalKey(SDLK_ESCAPE,0);
 CHECK(load("First Light.phase.json"));
 puts("PASS: cut markers, lossless partition, bank, pads, new pattern, recording, cross-track paste, save and reload.");
 puts("PASS: named saves, Save As, take isolation, cancelled open and conflict protection.");
 puts("PASS: four independent MIDI note pairs live and replayed, chord persistence, mouse block edits and pattern doubling.");
 puts("PASS: new project, kit, skip, track insert/delete, undo, hidden rows, mixed lengths and live recording.");
 puts("PASS: Exit, cancel with draft, apply + save, keyboard navigation and discard.");
 puts("PASS: sample selection, preview, cancel, trim, reverse, WAV round trip and project persistence.");
 puts("PASS: sample mixer, 224 rows, recording, MIDI bytes, live pattern change, project reload.");return 0;
}
