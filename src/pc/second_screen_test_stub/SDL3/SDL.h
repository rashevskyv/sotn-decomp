// second_screen_test.c: one thread, no SDL
typedef int SDL_Mutex;
typedef struct { int v; } SDL_AtomicInt;
static inline SDL_Mutex* SDL_CreateMutex(void) { static SDL_Mutex m; return &m; }
static inline void SDL_LockMutex(SDL_Mutex* m) { (void)m; }
static inline void SDL_UnlockMutex(SDL_Mutex* m) { (void)m; }
static inline int SDL_GetAtomicInt(SDL_AtomicInt* a) { return a->v; }
static inline void SDL_SetAtomicInt(SDL_AtomicInt* a, int v) { a->v = v; }
