/* The Pandory session exposes a shared default PCM through libasound.
 * Use SDL only for audio. Input, USB MIDI and fbdev stay on the console path. */
#include <SDL_audio.h>
int initSharedAudio(void);
void quitSharedAudio(void);
static SDL_AudioDeviceID shared;
static atomic_int heardSignal;
static void sharedMixer(void *ctx, Uint8 *stream, int size){
 pthread_mutex_lock(&audioLock);
 mixer(ctx,stream,size);
 pthread_mutex_unlock(&audioLock);
 if(!atomic_load(&heardSignal)){
  const int16_t *pcm=(const int16_t *)stream;
  for(int i=0;i<size/2;i++)if(pcm[i]){
   atomic_store(&heardSignal,1);break;
  }
 }
}
static void openAudio(void){
 if(initSharedAudio()<0){
  fprintf(stderr,"Audio init failed: %s\n",SDL_GetError());return;
 }
 SDL_AudioSpec want={0},got={0};
 want.freq=44100;want.format=AUDIO_S16SYS;want.channels=2;
 want.samples=512;want.callback=sharedMixer;
 for(int attempt=0;attempt<3;attempt++){
  shared=SDL_OpenAudioDevice(NULL,0,&want,&got,0);
  if(shared)break;
  fprintf(stderr,"Default PCM open failed: %s\n",SDL_GetError());
  if(attempt<2)usleep(150000);
 }
 if(!shared){quitSharedAudio();return;}
 audioRate=got.freq;dev=1;
 fprintf(stderr,"Shared PCM: %s default stereo %d Hz, %u frames\n",
         SDL_GetCurrentAudioDriver(),got.freq,got.samples);
 SDL_PauseAudioDevice(shared,0);
}
static void closeAudio(void){
 if(shared){
  SDL_CloseAudioDevice(shared);quitSharedAudio();shared=0;
  fprintf(stderr,"Nonzero audio sent to SDL: %s\n",atomic_load(&heardSignal)?"yes":"no");
 }
 dev=0;
}
static int checkShared(void){
 int pipes[2];CHECK(!pipe(pipes));mid=pipes[1];midiIndex=0;
 openAudio();CHECK(dev);
 trigger(0,48,96,2,0,-1,0);trigger(4,60,96,2,0,-1,0);
 CHECK(!voices[0].hw&&voices[4].hw);
 for(int i=0;i<100&&!atomic_load(&heardSignal);i++)usleep(10000);
 CHECK(atomic_load(&heardSignal));
 disconnectMidi();closeAudio();
 if(getenv("PHASE_TEST_CAPTURE")){
  FILE *fp=fopen("/tmp/test.raw","rb");CHECK(fp);
  int16_t block[1024];size_t frames;int nonzero=0;
  while((frames=fread(block,4,512,fp))){
   for(size_t j=0;j<frames;j++){
    CHECK(block[2*j]==block[2*j+1]);
    if(block[2*j])nonzero++;
   }
  }
  CHECK(!ferror(fp));fclose(fp);CHECK(nonzero>100);
  printf("PASS: captured %d nonzero stereo frames from ALSA.\n",nonzero);
 }
 u8 data[7];CHECK(read(pipes[0],data,sizeof data)==6);close(pipes[0]);
 CHECK((data[0]&240)==144&&data[1]==60&&(data[3]&240)==128);
 puts("PASS: nonzero sample callback and simultaneous MIDI note on/off.");
 return 0;
}
