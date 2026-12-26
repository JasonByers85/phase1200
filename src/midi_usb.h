/* Standard USB MIDI 1.0, cable 0. Only use unbound streaming interfaces.
 * No driver detach, mode changes, control requests or firmware commands. */
#ifdef __linux__
#include <sys/ioctl.h>
#include <linux/usbdevice_fs.h>
#endif
struct MidiPort {char path[100],label[32];unsigned iface,ep;};
static struct MidiPort ports[24];
static int midiCount,midiIndex=-1;
static int attrNum(const char *dir,const char *name,int base){
 char path[512],v[32],*end;
 if(snprintf(path,sizeof path,"%s/%s",dir,name)>=(int)sizeof path)return -1;
 FILE *f=fopen(path,"r");if(!f)return -1;
 int ok=fgets(v,sizeof v,f)!=NULL;fclose(f);if(!ok)return -1;
 long n=strtol(v,&end,base);
 return end!=v&&n>=0&&n<=65535?(int)n:-1;
}
static int usbCandidate(const char *path,struct MidiPort *port){
 if(attrNum(path,"bInterfaceClass",16)!=1||attrNum(path,"bInterfaceSubClass",16)!=3||
    attrNum(path,"bInterfaceProtocol",16)!=0||attrNum(path,"bAlternateSetting",10)!=0)return 0;
 int bus=attrNum(path,"../busnum",10),dev=attrNum(path,"../devnum",10),iface=attrNum(path,"bInterfaceNumber",16);
 if(bus<1||bus>999||dev<1||dev>127||iface<0||iface>255)return 0;
 char sub[400];snprintf(sub,sizeof sub,"%s/driver",path);
 struct stat st;if(lstat(sub,&st)==0||errno!=ENOENT)return -1;
 DIR *dir=opendir(path);if(!dir)return 0;
 int out=0;struct dirent *e;
 while((e=readdir(dir))){
  if(strncmp(e->d_name,"ep_",3))continue;
  if(snprintf(sub,sizeof sub,"%s/%s",path,e->d_name)>=(int)sizeof sub)continue;
  int ep=attrNum(sub,"bEndpointAddress",16),attr=attrNum(sub,"bmAttributes",16);
  if(ep>0&&ep<16&&attr>=0&&(attr&3)==2){out=ep;break;}
 }
 closedir(dir);if(!out)return 0;
 port->iface=iface;port->ep=out;
 snprintf(port->path,sizeof port->path,"/dev/bus/usb/%03d/%03d",bus,dev);
 snprintf(port->label,sizeof port->label,"USB %d.%d",bus,dev);
 return 1;
}
static int usbScan(const char *root){
 DIR *dir=opendir(root);if(!dir)return -2;
 int found=0;struct dirent *e;char path[320];
 while(midiCount<COUNT(ports)&&(e=readdir(dir))){
  if(!strchr(e->d_name,':'))continue;
  if(snprintf(path,sizeof path,"%s/%s",root,e->d_name)>=(int)sizeof path)continue;
  int res=usbCandidate(path,&ports[midiCount]);
  if(res==1){fprintf(stderr,"MIDI USB %s interface %u ep %02x\n",ports[midiCount].path,ports[midiCount].iface,ports[midiCount].ep);midiCount++;found++;}
  else if(res<0&&!found)found=-1;
 }
 closedir(dir);return found;
}
static void usbNote(u8 packet[4],int code,int n,int v){
 packet[0]=(code>>4)&15;packet[1]=code;packet[2]=n;packet[3]=v;
}
static int transmitMidi(int code,int n,int v){
 if(mid<0||midiIndex<0)return 0;
#ifdef __linux__
 if(ports[midiIndex].ep){
  u8 packet[4];usbNote(packet,code,n,v);
  struct usbdevfs_bulktransfer t={.ep=ports[midiIndex].ep,.len=4,.timeout=12,.data=packet};
  int rc=ioctl(mid,USBDEVFS_BULK,&t);
  if(rc==4)return 1;
  if(rc>=0)errno=EIO;
  return 0;
 }
#endif
 u8 m[]={code,n,v};ssize_t rc=write(mid,m,sizeof m);
 if(rc==3)return 1;
 if(rc>=0)errno=EIO;
 return 0;
}
static void scanMidi(const char *raw,const char *usb){
 midiCount=0;memset(ports,0,sizeof ports);
 DIR *dir=opendir(raw);int err=dir?0:errno;
 if(dir){struct dirent *entry;while((entry=readdir(dir))&&midiCount<COUNT(ports)){
   int card,device;char ext;
   if(sscanf(entry->d_name,"midiC%dD%d%c",&card,&device,&ext)==2&&card>=0&&device>=0){
    struct MidiPort *p=ports+midiCount++;
    snprintf(p->path,sizeof p->path,"%s/midiC%dD%d",raw,card,device);
    snprintf(p->label,sizeof p->label,"midiC%dD%d",card,device);
   }
  }closedir(dir);}
 int rawCount=midiCount,found=usbScan(usb);
 fprintf(stderr,"MIDI scan: %d ALSA, %d USB outputs, sysfs=%d, snd errno=%d\n",rawCount,midiCount-rawCount,found,err);
 if(!midiCount){
  if(err==EACCES)status("No permission to list /dev/snd. Check audio group permissions.");
  else if(found==-2)status("No ALSA MIDI port. Linux USB device list unavailable. F6 rescans.");
  else if(found==-1)status("USB MIDI interface in use by a driver. No ALSA output visible. F6 rescans.");
  else status("No ALSA or USB MIDI 1.0 output found. Check cable and USB mode, then F6.");
  fprintf(stderr,"%s\n",msg);
 }
}
