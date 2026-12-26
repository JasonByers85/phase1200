// A rectangular selection and a value-copy clipboard. No shared cells between bars.
static Cell clipboard[R][N];

static int insideBlock(int r,int i){
 return mark.active&&mark.pattern==pat&&r>=mark.top&&r<=mark.bottom&&i>=mark.left&&i<=mark.right;
}
static void selectRect(int a,int b,int x,int y){
 mark.active=1;mark.pattern=pat;mark.top=a<b?a:b;mark.bottom=a>b?a:b;
 mark.left=x<y?x:y;mark.right=x>y?x:y;dirty=1;
}
static void blockStart(int r,int c,int all){
 int top=firstRow();clearBlock();
 mark.view=top;mark.anchor=r;mark.column=c;mark.all=all;mark.drag=1;
 mark.pattern=pat;mark.edgeAt=now+180;
 if(all)selectRect(r,r,0,N-1);
 row=r;col=c;
}
static void blockMove(int x,int y){
 if(!mark.drag)return;
 if(modal||playing||mark.pattern!=pat){clearBlock();return;}
 int dest=clamp(mark.view+clamp(y-165,0,417)/19,0,rows()-1);
 int destCol=clamp((x-38)/96,0,N-1);
 if(mark.all||dest!=mark.anchor||destCol!=mark.column||mark.active){
  selectRect(mark.anchor,dest,mark.all?0:mark.column,mark.all?N-1:destCol);
  status("Selected %d rows x %d tracks. Duplicate copies below. Double repeats the entire pattern.",
         mark.bottom-mark.top+1,mark.right-mark.left+1);
 }
}
static void blockScroll(void){
 if(!mark.drag||now<mark.edgeAt||rows()<=22)return;
 int d=mouseY<165?-1:mouseY>=583?1:0;
 if(d){mark.view=clamp(mark.view+d,0,rows()-22);mark.edgeAt=now+65;blockMove(mouseX,mouseY);}
}
static void blockEnd(void){
 if(mark.drag&&mark.active){row=mark.top;col=mark.left;}
 mark.drag=0;dirty=1;
}
static void blockEdit(int cmd){
 if(cmd==ALLCELLS){selectRect(0,rows()-1,0,N-1);status("Entire pattern selected.");return;}
 int has=mark.active&&mark.pattern==pat;
 int r=has?mark.top:row,c=has?mark.left:col;
 int h=has?mark.bottom-r+1:1,w=has?mark.right-c+1:1;
 if(cmd==DOUBLEPAT){r=c=0;h=rows();w=N;}
 if(cmd==PASTEBLOCK){
  if(!clipH){status("Clipboard empty. Select notes and copy first.");return;}
  h=clipH;w=clipW;
 }
 int dest=r+((cmd==DUPBLOCK||cmd==DOUBLEPAT)?h:0);
 if(dest+h>R||c+w>N){status("Block exceeds 128 rows or 12 tracks. Nothing changed.");return;}
 Cell (*grid)[N]=p.pat[pat].row;
 if(cmd==PASTEBLOCK){
  EACH(a,h)EACH(b,w)if(c+b<4&&countPitches(clipboard[a][b])>1){
   status("Chords need a MIDI track. Paste into M1-M8.");return;
  }
 }
 if(cmd!=COPYBLOCK)stop();
 if(cmd==COPYBLOCK||cmd==CUTBLOCK){
  clipH=h;clipW=w;EACH(a,h)EACH(b,w){
   Cell v=grid[r+a][c+b];
   if(v.note&&c+b<4)v.inst=cellSlot(v,c+b)+1;
   clipboard[a][b]=v;
  }
  if(cmd==COPYBLOCK){status("Copied %d rows x %d tracks. Click destination, then Paste.",h,w);return;}
 }
 snap(pat);
 EACH(a,h)EACH(b,w){
  if(cmd==CUTBLOCK||cmd==CLEARBLOCK)grid[r+a][c+b]=(Cell){0};
  else{
   Cell v=cmd==PASTEBLOCK?clipboard[a][b]:grid[r+a][c+b];
   if(c+b>=4)v.inst=0;
   grid[dest+a][c+b]=v;
  }
  if(c+b<4)grid[dest+a][c+b].poly=0;
 }
 if(dest+h>rows())p.pat[pat].rows=dest+h;
 if(cmd==DOUBLEPAT){clearBlock();row=0;status("Doubled to %d independent rows. Space plays from row 00.",rows());}
 else{
  row=dest;col=c;selectRect(dest,dest+h-1,c,c+w-1);
  status("%s %d rows x %d tracks. Ctrl+Z undoes.",cmd==CUTBLOCK?"Cut":cmd==CLEARBLOCK?"Cleared":cmd==PASTEBLOCK?"Pasted":"Duplicated",h,w);
 }
}
static const struct {int x,w,id;const char *name;} tools[]={
 {6,85,ALLCELLS,"All"},{95,82,CUTBLOCK,"Cut"},{181,82,COPYBLOCK,"Copy"},
 {267,86,PASTEBLOCK,"Paste"},{357,117,DUPBLOCK,"Duplicate"},{478,144,DOUBLEPAT,"Double pattern"},
 {626,78,UNDO,"Undo"}
};
static void blockBar(void){
 EACH(i,COUNT(tools))btn(tools[i].x,585,tools[i].w,tools[i].name,tools[i].id==DOUBLEPAT?GOLD:FACE);
 if(mark.active&&mark.pattern==pat)
  text(719,591,NAVY,"Rows %02X-%02X  /  %d rows x %d tracks",mark.top,mark.bottom,mark.bottom-mark.top+1,mark.right-mark.left+1);
 else{
  Cell c=p.pat[pat].row[row][col];
  int count=countPitches(c);
  if(count>1){
   text(719,591,NAVY,"Chord");
   EACH(j,count){
    Pitch q=pitch(c,j);const char *n=&"C-C#D-D#E-F-F#G-G#A-A#B-"[2*(q.note%12)];
    text(779+j*99,591,NAVY,"%.2s%d %dr",n,q.note/12-1,q.len?q.len:p.gate[col]);
   }
  }else if(col<4){
   btn(714,585,140,"Bank  Ctrl+I",MINT);
   int id=instrument(col);
   if(p.pads[col])text(868,591,NAVY,"Pads %02d-%02d    %.16s",id+1,id+p.sm[id].cuts,noteKeys);
   else text(868,591,NAVY,"Inst %02d   Page +/-    F9 edit & slice",id+1);
  }else text(719,591,NAVY,"Drag notes or row numbers to select   /   F2 Live record");
 }
}
