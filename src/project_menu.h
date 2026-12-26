// Project and pattern tools for both the framebuffer and SDL builds.
static void action(int a);
static const struct MenuItem {const char *name,*shortcut;int id;} fileItems[]={
 {"New project...","Ctrl+Shift+N",NEWPROJECT},{"Load project...","F3",OPEN},
 {"Save project","F4 / Ctrl+S",SAVE},{"Save as...","Ctrl+Shift+S",SAVEAS},
 {"Save new take","Ctrl+T",TAKE},{"Exit...","Ctrl+Q",QUIT}
},editItems[]={
 {"Undo","Ctrl+Z",UNDO},{"Select all","Ctrl+A",ALLCELLS},
 {"Cut","Ctrl+X",CUTBLOCK},{"Copy","Ctrl+C",COPYBLOCK},{"Paste","Ctrl+V",PASTEBLOCK},
 {"Duplicate below","Ctrl+B",DUPBLOCK},{"Double pattern","Ctrl+Shift+D",DOUBLEPAT},
 {"New pattern","Ctrl+N",NEW},{"Copy pattern","Ctrl+D",COPY},
 {"Pattern length...","Ctrl+L",LENGTH},{"Note skip...","Shift+, / .",SKIPROWS},
 {"Insert track row","Shift+Enter",INSERTROW},{"Delete track row","Shift+Del",DELETEROW}
};
static int menuPos,keepKit,createChoice,settingValue,settingPat,typed;
static char draftName[41];
static int menuCount(void){return modal==FILEMENU?COUNT(fileItems):COUNT(editItems);}
static const struct MenuItem *menuItems(void){return modal==FILEMENU?fileItems:editItems;}
static void chooseItem(int index){int a=menuItems()[index].id;modal=0;action(a);}
static void shiftTrack(int insert){
 int at=row,track=col,last=rows()-1;
 clearBlock();stop();Cell (*lines)[N]=p.pat[pat].row;
 Cell tail={0};
 // An immediate delete reverses insertion even when the last row was full.
 if(!insert&&undoCount){
  Undo *u=&undo[undoCount-1];
  if(u->id==pat&&u->insertAt==at&&u->insertTrack==track)tail=u->data.row[last][track];
 }
 snap(pat);
 if(insert){
  undo[undoCount-1].insertAt=at;undo[undoCount-1].insertTrack=track;
  for(int r=last;r>at;r--)lines[r][track]=lines[r-1][track];
  lines[at][track]=(Cell){0};
 }else{
  for(int r=at;r<last;r++)lines[r][track]=lines[r+1][track];
  lines[last][track]=tail;
 }
 status("%s row %02X on %c%d. Ctrl+Z to undo.",insert?"Inserted":"Deleted",at,track<4?'S':'M',track<4?track+1:track-3);
}
static void setSkip(int value){
 noteSkip=clamp(value,0,R-1);
 status("Step entry advances %d row%s. Live record follows playback.",noteSkip,noteSkip==1?"":"s");
}
static void setRows(int index,int value){
 value=clamp(value,1,R);
 if(value==p.pat[index].rows)return;
 clearBlock();snap(index);p.pat[index].rows=value;
 if(pat==index)row%=value;
 if(rec)recPat=-1;
 memset(skip,0,sizeof skip);
 status("P%02X now plays %d rows. Longer settings reveal hidden notes.",index,value);
}
static void beginSetting(int kind){
 modal=kind;typed=0;settingPat=pat;settingValue=kind==SETROWS?rows():noteSkip;
}
static void drawSetting(int x,const char *label,int value){
 char buf[16];snprintf(buf,sizeof buf,"%s %3d",label,value);
 btn(x,31,34,"-",FACE);btn(x+36,31,94,buf,BLUE);btn(x+132,31,34,"+",FACE);
}
static void settingClick(int x){
 int isSkip=x>=1025,dx=x-(isSkip?1025:852);
 if(dx<0||dx>=166)return;
 if(dx>=34&&dx<132){beginSetting(isSkip?SETSKIP:SETROWS);return;}
 int delta=dx<34?-1:1;
 if(isSkip)setSkip(noteSkip+delta);else setRows(pat,rows()+delta);
}
static const int rowPresets[]={8,16,24,32,48,64,96,128},skipPresets[]={0,1,2,3,4,6,8,16};
static const int *presets(void){return modal==SETROWS?rowPresets:skipPresets;}
static void applySetting(void){
 int min=modal==SETROWS,max=min?R:R-1;
 if(settingValue<min||settingValue>max){typed=0;status("Enter a value from %d to %d.",min,max);return;}
 if(min)setRows(settingPat,settingValue);else setSkip(settingValue);
 modal=0;
}
static char saveName[49];
static int afterSave,nameSelected;
static void createProject(int choice);
static void finishSave(int after){
 modal=0;
 if(after==QUIT)quit=1;
 else if(after==OPEN)browse(FILES);
 else if(after==NEWPROJECT)createProject(1);
}
static int nameChar(int k){
 return (k>='a'&&k<='z')||(k>='A'&&k<='Z')||(k>='0'&&k<='9')||k==' '||k=='-'||k=='_';
}
static void requestSave(int as,int after){
 stop();
 if(!as&&!protectedFile(sourceFile)){
  if(saveNamed(NULL))finishSave(after);
  return;
 }
 afterSave=after;modal=SAVEFORM;nameSelected=1;
 snprintf(saveName,sizeof saveName,"%.42s",p.name);
 for(char *q=saveName;*q;q++)if(!nameChar(*q))*q='-';
 char path[80];snprintf(path,sizeof path,"%s.phase.json",saveName);
 if(protectedFile(path)||access(path,F_OK)==0)strcat(saveName," Copy");
 status("Type to replace the suggested name. Enter saves. Esc cancels.");
}
static void saveFormKey(SDL_Keycode k,int shift){
 if(k==SDLK_ESCAPE){
  modal=afterSave==NEWPROJECT?CREATE:0;createChoice=2;
  status("Save cancelled. Your project is still open.");return;
 }
 if(k==SDLK_RETURN||k==SDLK_KP_ENTER){
  size_t len=strlen(saveName);while(len&&saveName[len-1]==' ')saveName[--len]=0;
  if(!len){status("Enter a name first.");return;}
  if(saveNamed(saveName))finishSave(afterSave);else nameSelected=1;
  return;
 }
 if(k==SDLK_LEFT||k==SDLK_RIGHT){nameSelected=0;return;}
 if(k==SDLK_BACKSPACE||k==SDLK_DELETE){
  size_t n=strlen(saveName);
  if(nameSelected)saveName[0]=0;else if(n)saveName[n-1]=0;
  nameSelected=0;return;
 }
 if(nameChar(k)){
  if(nameSelected)saveName[0]=0;
  nameSelected=0;size_t n=strlen(saveName);
  if(n<48&&(n||k!=' ')){
   if(k=='-'&&shift)k='_';
   if(shift&&k>='a'&&k<='z')k-=32;
   saveName[n]=k;saveName[n+1]=0;
  }
 }
}
static void saveFormPanel(void){
 box(228,184,744,264,NAVY);box(231,187,738,258,FACE);
 box(235,191,730,28,BLUE);text(250,197,LITE,"Save project as");
 text(253,238,NAVY,"Project name");
 box(253,264,694,34,NAVY);
 if(nameSelected)box(261,270,8*strlen(saveName)+6,21,MINT);
 text(264,272,nameSelected?NAVY:MINT,"%s%s",saveName,nameSelected?"":"_");
 text(254,311,NAVY,"File    %s.phase.json",saveName);
 text(254,341,NAVY,"This becomes your working project. Existing files are kept.");
 btn(336,389,257,"Save project  [Enter]",MINT);btn(618,389,246,"Cancel  [Esc]",FACE);
}
static void createProject(int choice){
 if(choice==2){modal=0;return;}
 if(choice==0){requestSave(0,NEWPROJECT);return;}
 Sample kit[BANK_SIZE]={0};
 if(!keepKit){
  EACH(i,4){
   kit[i]=(Sample){.name="Empty",.hz=WAV_RATE,.size=256,.pcm=calloc(256,1)};
   if(!kit[i].pcm){EACH(j,4)free(kit[j].pcm);status("Out of memory. Project unchanged.");return;}
  }
 }
 stop();closeEditor();resetHistory();
 if(keepKit)memcpy(kit,p.sm,sizeof kit);else dispose(&p);
 memset(&p,0,sizeof p);memcpy(p.sm,kit,sizeof kit);
 p.bpm=120;p.loop=p.ns=p.np=1;p.step[0]=(Step){0,1};p.pat[0].rows=DEFAULT_ROWS;
 strcpy(p.pat[0].name,"Pattern 00");
 snprintf(p.name,sizeof p.name,"%s",draftName[0]?draftName:"Untitled");
 const int gate[]={2,3,1,6,2,3,1,6};
 EACH(i,8){p.ch[4+i]=i+1;p.gate[4+i]=gate[i];}
 pat=row=col=song=step=pass=modal=0;octave=3;vel=96;
 remember("",NULL,0);
 status("New project. Shift+F9 imports samples. F4 saves your project.");
}
static void projectPanel(void){
 if(modal==SAVEFORM){saveFormPanel();return;}
 if(modal==FILEMENU||modal==EDITMENU){
  int x=left(modal==FILEMENU?FILEBTN:EDITBTN);
  box(x,59,308,menuCount()*28+8,NAVY);
  EACH(i,menuCount()){
   int y=63+28*i;
   box(x+4,y,300,28,i==menuPos?MINT:FACE);
   text(x+12,y+6,NAVY,"%s",menuItems()[i].name);
   text(x+194,y+6,DARK,"%s",menuItems()[i].shortcut);
  }
  return;
 }
 box(228,166,744,302,NAVY);box(231,169,738,296,FACE);
 box(235,173,730,28,BLUE);
 if(modal==CREATE){
  text(250,179,LITE,"New project   /   120 BPM   /   32 rows");
  text(255,221,NAVY,"Name");box(330,214,613,30,NAVY);
  text(340,221,MINT,"%s_",draftName[0]?draftName:"Untitled");
  text(255,265,NAVY,"Samples");
  btn(330,259,245,"Empty slots",keepKit?FACE:MINT);btn(581,259,245,"Keep current kit",keepKit?MINT:FACE);
  text(255,311,NAVY,"Current project   %.57s",p.name);
  text(255,338,NAVY,"Save this project first? Discard loses unsaved edits.");
  const char *names[]={"Save and create","Discard and create","Cancel"};
  EACH(i,3){
   int x=255+235*i;if(i==createChoice)box(x-3,376,224,34,BLUE);
   btn(x,379,218,names[i],i==0?MINT:i==1?0xffc7c7:FACE);
  }
  text(255,430,NAVY,"Up/down   Kit      Tab or arrows   Choose      Enter   Confirm      Esc   Cancel");
 }else{
  int len=modal==SETROWS;
  text(250,179,LITE,len?"Pattern %02X   /   Length in rows":"Note entry   /   Skip in rows",settingPat);
  text(255,223,NAVY,len?"Type 1 to 128. Shorter lengths hide notes beyond the end.":"Type 0 to 127. Zero stays on this row. Four advances one beat.");
  box(537,257,126,40,NAVY);text(588,269,MINT,"%3d",settingValue);
  EACH(i,8){char b[8];snprintf(b,sizeof b,"%d",presets()[i]);btn(256+87*i,320,78,b,settingValue==presets()[i]?MINT:FACE);}
  btn(376,377,211,"Apply  [Enter]",MINT);btn(608,377,211,"Cancel  [Esc]",FACE);
  text(310,430,NAVY,"Click a preset or type a value. Up / Down changes it by one.");
 }
}
static void projectKey(SDL_Keycode k,int shift){
 if(modal==SAVEFORM){saveFormKey(k,shift);return;}
 if(k==SDLK_ESCAPE){modal=0;return;}
 int ok=k==SDLK_RETURN||k==SDLK_KP_ENTER;
 if(modal==FILEMENU||modal==EDITMENU){
  if(k==SDLK_LEFT||k==SDLK_RIGHT){modal=modal==FILEMENU?EDITMENU:FILEMENU;menuPos=0;}
  if(k==SDLK_DOWN||k==SDLK_UP)menuPos=wrap(menuPos+(k==SDLK_UP?-1:1),menuCount());
  if(ok)chooseItem(menuPos);
 }else if(modal==CREATE){
  int n=strlen(draftName);
  if(k==SDLK_UP||k==SDLK_DOWN)keepKit=!keepKit;
  else if(ok)createProject(createChoice);
  else if(k==SDLK_LEFT||k==SDLK_RIGHT||k==SDLK_TAB)
   createChoice=wrap(createChoice+(k==SDLK_LEFT||(k==SDLK_TAB&&shift)?-1:1),3);
  else if(k==SDLK_BACKSPACE&&n)draftName[n-1]=0;
  else if(n<40&&((k>='a'&&k<='z')||(k>='0'&&k<='9')||k=='-'||(k==' '&&n))){
   draftName[n]=shift&&k>='a'&&k<='z'?k-32:k;draftName[n+1]=0;
  }
 }else{
  if(ok)applySetting();
  else if(k>='0'&&k<='9'){settingValue=(typed&&settingValue<100?settingValue*10:0)+k-'0';typed=1;}
  else if(k==SDLK_BACKSPACE){settingValue/=10;typed=1;}
  else if(k==SDLK_UP||k==SDLK_DOWN){
   int min=modal==SETROWS;settingValue=clamp(settingValue+(k==SDLK_UP?1:-1),min,min?R:R-1);typed=0;
  }
 }
}
static void projectClick(int x,int y){
 if(modal==SAVEFORM){
  if(y>=264&&y<298&&x>=253&&x<947)nameSelected=0;
  if(y>=389&&y<417){
   if(x>=336&&x<593)saveFormKey(SDLK_RETURN,0);
   if(x>=618&&x<864)saveFormKey(SDLK_ESCAPE,0);
  }
  return;
 }
 if(modal==FILEMENU||modal==EDITMENU){
  int dx=x-left(modal==FILEMENU?FILEBTN:EDITBTN);
  if(y>=63&&dx>=4&&dx<304&&(y-63)/28<menuCount())chooseItem((y-63)/28);
  else if(y>=31&&y<59&&x>=4&&x<left(PLAY)){
   int menu=x<left(EDITBTN)?FILEMENU:EDITMENU;modal=menu==modal?0:menu;menuPos=0;
  }else modal=0;
 }else if(modal==CREATE){
  if(y>=259&&y<287&&x>=330&&x<826)keepKit=x>=581;
  if(y>=379&&y<407&&x>=255&&x<943&&(x-255)%235<218)createProject((x-255)/235);
 }else{
  if(y>=320&&y<348&&x>=256&&x<952&&(x-256)%87<78){settingValue=presets()[(x-256)/87];typed=0;}
  if(y>=377&&y<405){if(x>=376&&x<587)applySetting();else if(x>=608&&x<819)modal=0;}
 }
}
