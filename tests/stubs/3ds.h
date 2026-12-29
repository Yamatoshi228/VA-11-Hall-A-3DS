/* Minimal stand-ins so main.c can be syntax-checked off-device. Not for linking. */
#pragma once
#include <stdint.h>
#include <stddef.h>
typedef uint32_t u32; typedef int32_t Result;
#define R_SUCCEEDED(r) ((r) >= 0)
#define KEY_A 1
#define KEY_B 2
#define KEY_SELECT 4
#define KEY_START 8
#define KEY_DRIGHT 16
#define KEY_DLEFT 32
#define KEY_DUP 64
#define KEY_DDOWN 128
#define KEY_R 256
#define KEY_L 512
#define KEY_Y 2048
#define KEY_X 4096
#define KEY_TOUCH 1024
typedef struct { unsigned short px, py; } touchPosition;
void hidTouchRead(touchPosition *);
#define GFX_TOP 0
#define GFX_BOTTOM 1
#define GFX_LEFT 0
void gfxInitDefault(void); void gfxExit(void); int aptMainLoop(void); void hidScanInput(void); u32 hidKeysDown(void); u32 hidKeysHeld(void);
#define KEY_CPAD_UP (1u << 30)
#define KEY_CPAD_DOWN (1u << 31)
#define KEY_CPAD_RIGHT (1u << 28)
#define KEY_CPAD_LEFT (1u << 29)
Result romfsInit(void); Result romfsExit(void);
