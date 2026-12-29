#pragma once
#include "3ds.h"
typedef struct C3D_RenderTarget_ C3D_RenderTarget;
typedef struct { int dummy; } *C2D_SpriteSheet;
typedef struct { void *tex; void *subtex; } C2D_Image;
typedef struct { int dummy; } *C2D_TextBuf;
typedef struct { const char *s; int dummy[6]; } C2D_Text;
typedef struct { float a; } C2D_ImageTint;
#define C3D_DEFAULT_CMDBUF_SIZE 0x40000
#define C2D_DEFAULT_MAX_OBJECTS 4096
#define C3D_FRAME_SYNCDRAW 1
#define C2D_WithColor 1
#define C2D_WordWrap 2
void C3D_Init(size_t); void C3D_Fini(void); int C2D_Init(size_t); void C2D_Fini(void); void C2D_Prepare(void);
C3D_RenderTarget *C2D_CreateScreenTarget(int, int);
void C3D_FrameBegin(int); void C3D_FrameEnd(int);
void C2D_TargetClear(C3D_RenderTarget *, u32); void C2D_SceneBegin(C3D_RenderTarget *);
u32 C2D_Color32(int, int, int, int);
C2D_SpriteSheet C2D_SpriteSheetLoad(const char *); void C2D_SpriteSheetFree(C2D_SpriteSheet);
C2D_Image C2D_SpriteSheetGetImage(C2D_SpriteSheet, size_t);
int C2D_DrawImageAt(C2D_Image, float, float, float, const C2D_ImageTint *, float, float);
C2D_TextBuf C2D_TextBufNew(size_t); void C2D_TextBufDelete(C2D_TextBuf); void C2D_TextBufClear(C2D_TextBuf);
const char *C2D_TextParse(C2D_Text *, C2D_TextBuf, const char *); void C2D_TextOptimize(const C2D_Text *);
void C2D_DrawText(const C2D_Text *, u32 flags, float x, float y, float z, float sx, float sy, ...);

int C2D_DrawRectSolid(float, float, float, float, float, u32);
int C2D_DrawImageAtRotated(C2D_Image, float, float, float, float, const C2D_ImageTint *, float, float);
void C2D_AlphaImageTint(C2D_ImageTint *, float);
void C2D_PlainImageTint(C2D_ImageTint *, u32, float);
void host_text_trace(const char *, float, float, float, u32, float);
#define VA11_TEXT_TRACE(s, x, y, sz, c, w) host_text_trace((s), (x), (y), (sz), (c), (w))

typedef struct { float m[16]; } C3D_Mtx;                      /* view transforms are ignored by the host run */
static inline void C2D_ViewSave(C3D_Mtx *m) { (void)m; }
static inline void C2D_ViewRestore(const C3D_Mtx *m) { (void)m; }
static inline void C2D_ViewScale(float x, float y) { (void)x; (void)y; }
static inline void C2D_ViewTranslate(float x, float y) { (void)x; (void)y; }
