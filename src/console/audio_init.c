/* Keep the SDL window and keyboard types out of the fbdev translation unit. */
#include <SDL.h>
int initSharedAudio(void){return SDL_InitSubSystem(SDL_INIT_AUDIO);}
void quitSharedAudio(void){SDL_QuitSubSystem(SDL_INIT_AUDIO);}
