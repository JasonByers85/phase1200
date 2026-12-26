/* Compile-time interface to the tracker's existing key handlers. */
#include <pthread.h>
typedef uint8_t Uint8;
typedef uint32_t Uint32;
typedef int SDL_Keycode;
typedef struct {int sym,mod;} SDL_Keysym;
enum {
 SDL_BUTTON_LEFT=1,SDL_BUTTON_RIGHT=3,KMOD_SHIFT=1,KMOD_CTRL=2,
 SDLK_0='0',SDLK_9='9',SDLK_BACKSPACE=8,SDLK_COMMA=',',SDLK_DELETE=127,
 SDLK_EQUALS='=',SDLK_ESCAPE=27,SDLK_LEFTBRACKET='[',SDLK_RIGHTBRACKET=']',
 SDLK_MINUS='-',SDLK_PERIOD='.',SDLK_PLUS='+',SDLK_RETURN=13,SDLK_SPACE=' ',SDLK_TAB=9,
 SDLK_a='a',SDLK_d='d',SDLK_f='f',SDLK_g='g',SDLK_i='i',SDLK_l='l',SDLK_n='n',
 SDLK_q='q',SDLK_r='r',SDLK_s='s',SDLK_w='w',SDLK_z='z',
 SDLK_F1=256,SDLK_F8=263,SDLK_F9,SDLK_F10,SDLK_F11,SDLK_F12,
 SDLK_INSERT,SDLK_UP,SDLK_LEFT,SDLK_DOWN,SDLK_RIGHT,SDLK_PAGEUP,SDLK_PAGEDOWN,SDLK_KP_ENTER
};
static int audioRate=44100,dev;
static pthread_mutex_t audioLock=PTHREAD_MUTEX_INITIALIZER;
static Uint32 canvas[H][W];
static void displayFrame(void);
static void snapshot(const char *name);
