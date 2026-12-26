#define PHASE_CONSOLE
#include "../phase.c"
#include <linux/fb.h>
#include <linux/input.h>
#include <sys/mman.h>
#ifndef PHASE_SHARED_AUDIO
#include <tinyalsa/pcm.h>
#endif
#include <stdatomic.h>
#include <poll.h>
#include <signal.h>
#include <time.h>
#include <termios.h>
static struct fb_var_screeninfo v;
static struct fb_fix_screeninfo f;
static int fb=-1,bytes,ox,oy,dw,dh;
static uint8_t *map,*backup;
static unsigned *xmap,colors[3][256],alpha;
static volatile sig_atomic_t interrupt;
static void handleSignal(int sig){interrupt=sig;}
static double millis(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return 1000.*t.tv_sec+t.tv_nsec/1000000.;}
static int layout(void){
 if(v.bits_per_pixel!=16&&v.bits_per_pixel!=32)return 0;
 bytes=v.bits_per_pixel/8;
 if(f.type!=FB_TYPE_PACKED_PIXELS||f.visual!=FB_VISUAL_TRUECOLOR||v.xres<320||v.yres<200||v.xres>8192||v.yres>8192||
    (v.xoffset+(uint64_t)v.xres)*bytes>f.line_length||
    (v.yoffset+(uint64_t)v.yres)*f.line_length>f.smem_len||f.line_length%bytes)return 0;
 struct fb_bitfield rgb[]={v.red,v.green,v.blue,v.transp};
 for(int c=0;c<4;c++){
  unsigned len=rgb[c].length,shift=rgb[c].offset;
  if((!len&&c!=3)||len>8||shift>v.bits_per_pixel-len||rgb[c].msb_right)return 0;
  if(c==3){alpha=len?((1u<<len)-1)<<shift:0;break;}
  EACH(i,256)colors[c][i]=(unsigned)(i>>(8-len))<<shift;
 }
 dw=v.xres;dh=dw*H/W;
 if(dh>(int)v.yres){dh=v.yres;dw=dh*W/H;}
 ox=(v.xres-dw)/2;oy=(v.yres-dh)/2;
 xmap=malloc(dw*sizeof(*xmap));if(!xmap)return 0;
 EACH(i,dw)xmap[i]=i*W/dw;
 return 1;
}
static uint8_t *line(int y){return map+(v.yoffset+y)*f.line_length+v.xoffset*bytes;}
static void displayFrame(void){
 if(!map)return;
 EACH(y,dh){
  Uint32 *src=canvas[y*H/dh];uint8_t *out=line(oy+y)+ox*bytes;
  EACH(x,dw){
   unsigned a=src[xmap[x]],val=alpha|colors[0][(a>>16)&255]|colors[1][(a>>8)&255]|colors[2][a&255];
   if(bytes==4)((Uint32*)out)[x]=val;else ((uint16_t*)out)[x]=val;
  }
 }
}
static void snapshot(const char *name){
 // Self-tests exercise the actual scanout path in a memory-backed framebuffer.
 (void)name;displayFrame();
 if(!map||!line(oy+7)[(ox+5)*bytes])presentError=1;
}
static int openDisplay(void){
 fb=open("/dev/fb0",O_RDWR|O_CLOEXEC);
 if(fb<0||ioctl(fb,FBIOGET_FSCREENINFO,&f)||ioctl(fb,FBIOGET_VSCREENINFO,&v)){perror("Cannot use /dev/fb0");return 0;}
 fprintf(stderr,"Framebuffer %ux%u %u bpp\n",v.xres,v.yres,v.bits_per_pixel);
 if(!layout()){fprintf(stderr,"Unsupported framebuffer layout\n");return 0;}
 map=mmap(NULL,f.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,fb,0);
 if(map==MAP_FAILED){perror("framebuffer mmap");return 0;}
 backup=malloc(v.xres*v.yres*bytes);if(!backup)return 0;
 for(unsigned y=0;y<v.yres;y++){
  memcpy(backup+y*v.xres*bytes,line(y),v.xres*bytes);
  memset(line(y),0,v.xres*bytes);
 }
 return 1;
}
static void closeDisplay(void){
 if(backup){
  for(unsigned y=0;y<v.yres;y++)memcpy(line(y),backup+y*v.xres*bytes,v.xres*bytes);
  munmap(map,f.smem_len);free(backup);
 }
 if(fb>=0)close(fb);
 free(xmap);
}
#ifdef PHASE_SHARED_AUDIO
#include "shared_audio.h"
#else
static struct pcm *pcmOut;
static pthread_t worker;
static atomic_int ending,failed;
static void *output(void *unused){
 (void)unused;
 while(!atomic_load(&ending)){
  int16_t block[1024];
  pthread_mutex_lock(&audioLock);
  mixer(NULL,(u8*)block,sizeof block);
  pthread_mutex_unlock(&audioLock);
  for(int n=0;n<512&&!atomic_load(&ending);){
   int r=pcm_writei(pcmOut,block+2*n,512-n);
   if(r>0)n+=r;
   else if(r==0||errno==EAGAIN||errno==EINTR)usleep(1500);
   else{fprintf(stderr,"PCM output failed: %s\n",pcm_get_error(pcmOut));atomic_store(&failed,1);return NULL;}
  }
 }
 return NULL;
}
static int openPcm(int card,int device){
 int rates[]={44100,48000};
 EACH(i,2){
  struct pcm_config cfg={.channels=2,.format=PCM_FORMAT_S16_LE,.rate=rates[i],.period_size=512,.period_count=4,.start_threshold=1024};
  pcmOut=pcm_open(card,device,PCM_OUT|PCM_NONBLOCK,&cfg);
  if(pcmOut&&pcm_is_ready(pcmOut)){
   audioRate=pcm_get_rate(pcmOut);
   if(audioRate>0&&!pthread_create(&worker,NULL,output,NULL)){
    fprintf(stderr,"PCM C%dD%d stereo %d Hz\n",card,device,audioRate);return 1;
   }
  }
  fprintf(stderr,"PCM C%dD%d %d: %s\n",card,device,rates[i],pcmOut?pcm_get_error(pcmOut):"no handle");
  if(pcmOut)pcm_close(pcmOut);
  pcmOut=NULL;
 }
 return 0;
}
static void openAudio(void){
 if(openPcm(0,0)){dev=1;return;}
 DIR *dir=opendir("/dev/snd");
 if(dir){struct dirent *e;
  while((e=readdir(dir))){
   int c,d,pos=0;
   if(sscanf(e->d_name,"pcmC%dD%dp%n",&c,&d,&pos)==2&&pos&&!e->d_name[pos]&&(c||d)&&openPcm(c,d)){dev=1;break;}
  }
  closedir(dir);
 }
 if(!dev)status("No available stereo output. Check ALSA device permissions and phase-linux.log.");
}
static void closeAudio(void){
 if(pcmOut){atomic_store(&ending,1);pthread_join(worker,NULL);pcm_close(pcmOut);}
}
#endif
// The ARMv7 evdev ABI uses two 32-bit timestamp fields, even with 64-bit time_t in musl.
struct Event {uint32_t sec,usec;uint16_t type,code;int32_t value;};
static struct pollfd inputs[24];
static int ninputs,mods;
static int keymap(int k){
 if(k>=KEY_1&&k<=KEY_0)return "1234567890"[k-KEY_1];
 if(k>=KEY_Q&&k<=KEY_P)return "qwertyuiop"[k-KEY_Q];
 if(k>=KEY_A&&k<=KEY_L)return "asdfghjkl"[k-KEY_A];
 if(k>=KEY_Z&&k<=KEY_M)return "zxcvbnm"[k-KEY_Z];
 if(k>=KEY_F1&&k<=KEY_F10)return SDLK_F1+k-KEY_F1;
 switch(k){
 case KEY_F12:return SDLK_F12;case KEY_DELETE:return SDLK_DELETE;
 case KEY_TAB:return SDLK_TAB;case KEY_BACKSPACE:return SDLK_BACKSPACE;
 case KEY_INSERT:return SDLK_INSERT;case KEY_UP:return SDLK_UP;
 case KEY_LEFT:return SDLK_LEFT;case KEY_RIGHT:return SDLK_RIGHT;case KEY_DOWN:return SDLK_DOWN;
 case KEY_ENTER:case KEY_KPENTER:return SDLK_RETURN;case KEY_SPACE:return SDLK_SPACE;
 case KEY_ESC:return SDLK_ESCAPE;case KEY_LEFTBRACE:return '[';case KEY_RIGHTBRACE:return ']';
 case KEY_MINUS:case KEY_KPMINUS:return '-';case KEY_EQUAL:case KEY_KPPLUS:return '=';
 case KEY_PAGEUP:return SDLK_PAGEUP;case KEY_PAGEDOWN:return SDLK_PAGEDOWN;
 case KEY_DOT:return '.';case KEY_COMMA:return ',';default:return 0;
 }
}
static void processEvent(struct Event e){
 static double last=-1000;static int lastX,lastY;
 if(e.type==EV_REL){
  if(e.code==REL_X)mouseX=clamp(mouseX+e.value,0,W-1);
  if(e.code==REL_Y)mouseY=clamp(mouseY+e.value,0,H-1);
  if(mark.drag)blockMove(mouseX,mouseY);
  if(ed.drag&&modal==EDITOR)dragSelection(mouseX);
  if(ed.drag&&modal==SLICER)dragCut(mouseX);
  dirty=1;return;
 }
 if(e.type!=EV_KEY)return;
 if(e.code==BTN_LEFT||e.code==BTN_RIGHT){
  if(!e.value){ed.drag=0;blockEnd();return;}
  int twice=now-last<350&&abs(lastX-mouseX)<5&&abs(lastY-mouseY)<5;
  last=now;lastX=mouseX;lastY=mouseY;
  click(mouseX,mouseY,e.code==BTN_LEFT?SDL_BUTTON_LEFT:SDL_BUTTON_RIGHT,twice?2:1);return;
 }
 int flag=e.code==KEY_LEFTSHIFT?1:e.code==KEY_RIGHTSHIFT?2:e.code==KEY_LEFTCTRL?4:e.code==KEY_RIGHTCTRL?8:0;
 if(flag){if(e.value)mods|=flag;else mods&=~flag;return;}
 int k=keymap(e.code);if(!k)return;
 if(e.value)keydown((SDL_Keysym){k,((mods&3)?KMOD_SHIFT:0)|((mods&12)?KMOD_CTRL:0)},e.value==2);
 else keyUp(k);
}
static int hasKey(const unsigned char *bits,int bit){return bits[bit/8]&(1<<(bit%8));}
static int openInputs(void){
 DIR *dir=opendir("/dev/input");if(!dir){perror("/dev/input");return 0;}
 struct dirent *e;int keys=0;
 while(ninputs<COUNT(inputs)&&(e=readdir(dir))){
  if(strncmp(e->d_name,"event",5))continue;
  int fd=openat(dirfd(dir),e->d_name,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
  if(fd<0)continue;
  unsigned char bits[(KEY_MAX+8)/8]={0};
  int ok=ioctl(fd,EVIOCGBIT(EV_KEY,sizeof bits),bits)>=0;
  int keyboard=ok&&hasKey(bits,KEY_SPACE)&&hasKey(bits,KEY_Q);
  if(!keyboard&&(!ok||!hasKey(bits,BTN_LEFT))){close(fd);continue;}
  inputs[ninputs++]=(struct pollfd){fd,POLLIN,0};keys+=keyboard;
 }
 closedir(dir);fprintf(stderr,"Input: %d keyboard(s), %d pointer(s)\n",keys,ninputs-keys);
 return keys;
}
static void events(void){
 if(poll(inputs,ninputs,3)<=0)return;
 EACH(i,ninputs){
  if(inputs[i].revents&(POLLERR|POLLNVAL|POLLHUP)){
   close(inputs[i].fd);inputs[i].fd=-1;mods=0;ed.drag=0;blockEnd();stop();
   status("Input disconnected. Reconnect keyboard or mouse.");continue;
  }
  if(!(inputs[i].revents&POLLIN))continue;
  struct Event ev[32];ssize_t n=read(inputs[i].fd,ev,sizeof ev);
  if(n<0)continue;
  for(int j=0;j<n/(int)sizeof ev[0]&&!quit;j++)processEvent(ev[j]);
 }
}
static void refreshInputs(void){
 static double retry;
 if(now<retry)return;
 EACH(i,ninputs)if(inputs[i].fd<0){
  EACH(j,ninputs)if(inputs[j].fd>=0)close(inputs[j].fd);
  ninputs=0;retry=now+1200;
  if(openInputs())status("Input reconnected. Space plays.");
  else if(ninputs<COUNT(inputs))inputs[ninputs++]=(struct pollfd){-1,0,0};
  return;
 }
}
static int checkConsole(void){
 // Use actual RGB565 and XRGB memory layouts with padding and offsets.
 for(int i=0;i<2;i++){
  v=(struct fb_var_screeninfo){.xres=1280,.yres=720,.bits_per_pixel=i?32:16,.xoffset=3,.yoffset=2};
  v.red=(struct fb_bitfield){i?16:11,i?8:5,0};v.green=(struct fb_bitfield){i?8:5,i?8:6,0};v.blue=(struct fb_bitfield){0,i?8:5,0};
  f.line_length=1296*(v.bits_per_pixel/8);f.smem_len=f.line_length*722;f.visual=FB_VISUAL_TRUECOLOR;
  CHECK(layout());map=calloc(1,f.smem_len+16);CHECK(map);
  box(0,0,W,H,0x1952bc);displayFrame();
  CHECK(i?((unsigned*)line(oy))[0]==0x1952bc:((uint16_t*)line(oy))[0]==0x1a97);
  CHECK(!line(0)[0]&&!map[f.smem_len]);
  if(!i){free(map);free(xmap);}
 }
#ifdef PHASE_SHARED_AUDIO
 CHECK(!checkShared());
#endif
 dev=1;int rc=selftest();if(rc)return rc;
 quit=modal=0;
 processEvent((struct Event){.type=EV_KEY,.code=KEY_SPACE,.value=1});CHECK(playing);
 processEvent((struct Event){.type=EV_KEY,.code=KEY_LEFTCTRL,.value=1});
 processEvent((struct Event){.type=EV_KEY,.code=KEY_Q,.value=1});CHECK(modal==EXIT&&!playing);
 free(map);map=NULL;free(xmap);xmap=NULL;
 puts("PASS: direct 16/32-bit scanout, event translation and PC keyboard transport.");
 return 0;
}
static int probeHost(void){
 int fd=open("/dev/fb0",O_RDONLY|O_CLOEXEC);
 if(fd<0)perror("Framebuffer");
 else{
  if(ioctl(fd,FBIOGET_FSCREENINFO,&f)||ioctl(fd,FBIOGET_VSCREENINFO,&v))perror("Framebuffer layout");
  else fprintf(stderr,"Framebuffer: %ux%u %u bpp, usable=%d\n",v.xres,v.yres,v.bits_per_pixel,layout()&&access("/dev/fb0",R_OK|W_OK)==0);
  close(fd);
 }
 openInputs();
 EACH(i,ninputs)close(inputs[i].fd);
 FILE *fp=fopen("/proc/asound/pcm","r");
 if(fp){char b[256];while(fgets(b,sizeof b,fp))fputs(b,stderr);fclose(fp);}
 else perror("ALSA PCM list");
 scanMidi("/dev/snd","/sys/bus/usb/devices");
 EACH(i,midiCount)fprintf(stderr,"%s %s access=%s\n",ports[i].label,ports[i].path,access(ports[i].path,ports[i].ep?R_OK|W_OK:W_OK)?"unavailable":"ok");
 return 0;
}
int main(int argc,char **argv){
 directMode=1;
 int test=argc>1&&!strcmp(argv[1],"--selftest");
 if(argc==2&&!strcmp(argv[1],"--probe"))return probeHost();
 if(!test){
#ifdef PHASE_SHARED_AUDIO
  // AppRun sets the writable project folder and captures stderr.
  fprintf(stderr,"PHASE 1200 / framebuffer / shared PCM\n");
#else
  // Locate the USB folder even when launched by absolute path from a different cwd.
  char path[4096];ssize_t n=readlink("/proc/self/exe",path,sizeof(path)-1);
  if(n>0&&n<(ssize_t)sizeof(path)-1){path[n]=0;char *last=strrchr(path,'/');if(last){*last=0;if(chdir(path)){perror(path);return 1;}}}
  int log=open("phase-linux.log",O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0644);
  if(log>=0){dup2(log,2);if(log!=2)close(log);}
  fprintf(stderr,"PHASE 1200 / ARM Linux / direct framebuffer\n");
#endif
 }
 EACH(i,4096)wave[i]=sinf(i*6.28318530718f/4096);
 if(!load("First Light.phase.json")){fprintf(stderr,"%s\n",msg);return 4;}
 if(test)return checkConsole();
 if(!openInputs()){fprintf(stderr,"No keyboard available. Check Linux input access.\n");return 2;}
 signal(SIGINT,handleSignal);signal(SIGTERM,handleSignal);signal(SIGHUP,handleSignal);
 if(!openDisplay())return 3;
 openAudio();
#ifdef PHASE_SHARED_AUDIO
 if(!dev){closeDisplay();dispose(&p);return 5;}
#endif
 scanMidi("/dev/snd","/sys/bus/usb/devices");
 if(!dev)status("No PCM. Check phase-linux.log. F6 selects a MIDI output.");
 struct termios original;int tty=tcgetattr(0,&original)==0;
 if(tty){struct termios raw=original;cfmakeraw(&raw);tcsetattr(0,TCSAFLUSH,&raw);}
 double last=0;
 while(!quit&&!interrupt){
  now=millis();tick();events();refreshInputs();
#ifndef PHASE_SHARED_AUDIO
  if(dev&&atomic_load(&failed)){dev=0;status("Audio output stopped. See phase-linux.log.");}
#endif
  if(dirty&&now-last>=16){draw();last=now;}
 }
 stop();closeEditor();disconnectMidi();
 closeAudio();
 if(tty)tcsetattr(0,TCSAFLUSH,&original);
 EACH(i,ninputs)close(inputs[i].fd);
 closeDisplay();dispose(&p);fprintf(stderr,"PHASE exit\n");return 0;
}
