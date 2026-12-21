#include <3ds.h>
#include <citro2d.h>
#include <quirc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_ENTRIES 128
#define MAX_TXT_LINES 11

typedef struct {
    char name[64];
    bool isDir;
    off_t size;
} FileEntry;

FileEntry entries[MAX_ENTRIES];
int entryCount = 0;
int selIdx = 0;
int scrollIdx = 0;

char curPath[256] = "sdmc:/";
char statusMsg[80] = "SD Card Ready";
int appMode = 0; // 0=Explorer, 1=Text Reader, 2=QR Camera

char txtLines[MAX_TXT_LINES][56];
char txtTitle[64] = "";

struct quirc *qr = NULL;
u16 *camBuf = NULL;
C3D_Tex camTex;
Tex3DS_SubTexture camSubTex;
C2D_Image camImg;
bool camReady = false;
char qrResult[256] = "";

int cmpEntry(const void *a, const void *b) {
    const FileEntry *fa = (const FileEntry *)a;
    const FileEntry *fb = (const FileEntry *)b;
    if (fa->isDir != fb->isDir) return fa->isDir ? -1 : 1;
    return strcasecmp(fa->name, fb->name);
}

void scanDir(const char *path) {
    entryCount = 0;
    selIdx = 0;
    scrollIdx = 0;
    DIR *dir = opendir(path);
    if (!dir) {
        snprintf(statusMsg, sizeof(statusMsg), "Error: Cannot open folder");
        return;
    }
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL && entryCount < MAX_ENTRIES) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        strncpy(entries[entryCount].name, ent->d_name, 63);
        entries[entryCount].name[63] = '\0';

        char full[320];
        snprintf(full, sizeof(full), "%s%s%s", path, (path[strlen(path)-1] == '/') ? "" : "/", ent->d_name);
        struct stat st;
        if (stat(full, &st) == 0) {
            entries[entryCount].isDir = S_ISDIR(st.st_mode);
            entries[entryCount].size = st.st_size;
        } else {
            entries[entryCount].isDir = (ent->d_type == DT_DIR);
            entries[entryCount].size = 0;
        }
        entryCount++;
    }
    closedir(dir);
    if (entryCount > 1) qsort(entries, entryCount, sizeof(FileEntry), cmpEntry);
    snprintf(statusMsg, sizeof(statusMsg), "%d items in %.45s", entryCount, path);
}
void goParentDir(void) {
    if (strcmp(curPath, "sdmc:/") == 0) return;
    int len = strlen(curPath);
    if (len > 1 && curPath[len - 1] == '/') curPath[len - 1] = '\0';
    char *slash = strrchr(curPath, '/');
    if (slash && slash > curPath + 5) *(slash + 1) = '\0';
    else strcpy(curPath, "sdmc:/");
    scanDir(curPath);
}

void openTextFile(const char *fullPath, const char *name) {
    for (int i = 0; i < MAX_TXT_LINES; i++) txtLines[i][0] = '\0';
    strncpy(txtTitle, name, 63);
    FILE *f = fopen(fullPath, "rb");
    if (!f) {
        snprintf(statusMsg, sizeof(statusMsg), "Cannot read file");
        return;
    }
    char raw[600];
    size_t n = fread(raw, 1, sizeof(raw) - 1, f);
    fclose(f);
    raw[n] = '\0';

    int line = 0, col = 0;
    for (size_t i = 0; i < n && line < MAX_TXT_LINES; i++) {
        unsigned char c = (unsigned char)raw[i];
        if (c == '\r') continue;
        if (c == '\n' || col >= 52) {
            txtLines[line][col] = '\0';
            line++; col = 0;
            if (c == '\n') continue;
        }
        txtLines[line][col++] = (c >= 32 && c < 127) ? (char)c : '.';
    }
    if (line < MAX_TXT_LINES) txtLines[line][col] = '\0';
    appMode = 1;
}

void startQRCamera(void) {
    if (camReady) return;
    qr = quirc_new();
    if (!qr || quirc_resize(qr, 400, 240) < 0) {
        snprintf(statusMsg, sizeof(statusMsg), "QR engine error");
        return;
    }
    camBuf = (u16 *)malloc(400 * 240 * sizeof(u16));
    if (!camBuf) return;

    if (R_FAILED(camInit())) {
        snprintf(statusMsg, sizeof(statusMsg), "Camera init failed");
        return;
    }
    CAMU_SetSize(SELECT_OUT1, SIZE_CTR_TOP_LCD, CONTEXT_A);
    CAMU_SetOutputFormat(SELECT_OUT1, OUTPUT_RGB_565, CONTEXT_A);
    CAMU_SetFrameRate(SELECT_OUT1, FRAME_RATE_15);
    CAMU_SetNoiseFilter(SELECT_OUT1, true);
    CAMU_SetAutoExposure(SELECT_OUT1, true);
    CAMU_SetAutoWhiteBalance(SELECT_OUT1, true);
    CAMU_Activate(SELECT_OUT1);

    C3D_TexInit(&camTex, 512, 256, GPU_RGB565);
    C3D_TexSetFilter(&camTex, GPU_LINEAR, GPU_LINEAR);
    camSubTex.width = 400; camSubTex.height = 240;
    camSubTex.left = 0.0f; camSubTex.top = 1.0f;
    camSubTex.right = 400.0f / 512.0f; camSubTex.bottom = 1.0f - (240.0f / 256.0f);
    camImg.tex = &camTex; camImg.subtex = &camSubTex;

    qrResult[0] = '\0';
    camReady = true;
    appMode = 2;
    snprintf(statusMsg, sizeof(statusMsg), "Point camera at a QR Code");
}

void stopQRCamera(void) {
    if (!camReady) return;
    CAMU_Activate(SELECT_NONE);
    camExit();
    C3D_TexDelete(&camTex);
    if (camBuf) { free(camBuf); camBuf = NULL; }
    if (qr) { quirc_destroy(qr); qr = NULL; }
    camReady = false;
}

void processQRFrame(void) {
    if (!camReady) return;
    u32 maxBytes = 0;
    CAMU_GetMaxBytes(&maxBytes, 400, 240);
    CAMU_SetTransferBytes(PORT_CAM1, maxBytes, 400, 240);

    Handle camEvent = 0;
    CAMU_StartCapture(PORT_CAM1);
    CAMU_SetReceiving(&camEvent, camBuf, PORT_CAM1, 400 * 240 * 2, (s16)maxBytes);
    svcWaitSynchronization(camEvent, 300000000ULL);
    svcCloseHandle(camEvent);
    CAMU_StopCapture(PORT_CAM1);

    u16 *dst = (u16 *)camTex.data;
    for (int y = 0; y < 240; y++) {
        for (int x = 0; x < 400; x++) {
            u32 offset = (((y >> 3) * (512 >> 3) + (x >> 3)) << 6) +
                         ((x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3));
            dst[offset] = camBuf[y * 400 + x];
        }
    }
    GSPGPU_FlushDataCache(camTex.data, 512 * 256 * 2);

    int w, h;
    uint8_t *gray = quirc_begin(qr, &w, &h);
    for (int i = 0; i < 400 * 240; i++) {
        u16 p = camBuf[i];
        gray[i] = (uint8_t)(((p >> 11) & 0x1F) * 8);
    }
    quirc_end(qr);

    if (quirc_count(qr) > 0) {
        struct quirc_code code;
        struct quirc_data data;
        quirc_extract(qr, 0, &code);
        if (quirc_decode(&code, &data) == QUIRC_SUCCESS) {
            strncpy(qrResult, (char *)data.payload, sizeof(qrResult) - 1);
            qrResult[sizeof(qrResult) - 1] = '\0';
            snprintf(statusMsg, sizeof(statusMsg), "QR Decoded! Tap SAVE below");
        }
    }
}

void downloadOrSaveQR(void) {
    if (qrResult[0] == '\0') return;
    if (strncmp(qrResult, "http://", 7) == 0 || strncmp(qrResult, "https://", 8) == 0) {
        const char *fname = strrchr(qrResult, '/');
        fname = (fname && strlen(fname + 1) > 0) ? (fname + 1) : "download.bin";
        char outPath[320];
        snprintf(outPath, sizeof(outPath), "%s%s%s", curPath, (curPath[strlen(curPath)-1] == '/') ? "" : "/", fname);

        httpcContext ctx;
        if (R_SUCCEEDED(httpcOpenContext(&ctx, HTTPC_METHOD_GET, qrResult, 1))) {
            httpcSetSSLOpt(&ctx, SSLCOPT_DisableVerify);
            if (R_SUCCEEDED(httpcBeginRequest(&ctx))) {
                FILE *f = fopen(outPath, "wb");
                if (f) {
                    u8 buf[1024];
                    u32 rd = 0, total = 0;
                    Result r;
                    do {
                        r = httpcDownloadData(&ctx, buf, sizeof(buf), &rd);
                        if (rd > 0) { fwrite(buf, 1, rd, f); total += rd; }
                    } while (r == (Result)HTTPC_RESULTCODE_DOWNLOADPENDING);
                    fclose(f);
                    snprintf(statusMsg, sizeof(statusMsg), "Saved %s (%lu B)", fname, total);
                }
            }
            httpcCloseContext(&ctx);
        }
    } else {
        char outPath[320];
        snprintf(outPath, sizeof(outPath), "%s%sqr_scan.txt", curPath, (curPath[strlen(curPath)-1] == '/') ? "" : "/");
        FILE *f = fopen(outPath, "wb");
        if (f) {
            fwrite(qrResult, 1, strlen(qrResult), f);
            fclose(f);
            snprintf(statusMsg, sizeof(statusMsg), "Saved to qr_scan.txt!");
        }
    }
}
int main(int argc, char *argv[]) {
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    httpcInit(0);

    scanDir(curPath);

    C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget *bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    C2D_TextBuf dynBuf = C2D_TextBufNew(4096);

    u32 cBg     = C2D_Color32(18, 22, 32, 255);
    u32 cCard   = C2D_Color32(30, 36, 52, 255);
    u32 cSel    = C2D_Color32(45, 115, 210, 255);
    u32 cGold   = C2D_Color32(245, 195, 45, 255);
    u32 cCyan   = C2D_Color32(45, 195, 240, 255);
    u32 cGreen  = C2D_Color32(34, 165, 95, 255);
    u32 cRed    = C2D_Color32(195, 55, 65, 255);
    u32 cWhite  = C2D_Color32(255, 255, 255, 255);

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();
        touchPosition tc;
        hidTouchRead(&tc);

        if (kDown & KEY_START) break;

        if (appMode == 0) {
            if (kDown & KEY_UP && selIdx > 0) {
                selIdx--;
                if (selIdx < scrollIdx) scrollIdx = selIdx;
            }
            if (kDown & KEY_DOWN && selIdx < entryCount - 1) {
                selIdx++;
                if (selIdx >= scrollIdx + 8) scrollIdx = selIdx - 7;
            }
            if (kDown & KEY_B) goParentDir();
            if ((kDown & KEY_A) && entryCount > 0) {
                char full[320];
                snprintf(full, sizeof(full), "%s%s%s", curPath, (curPath[strlen(curPath)-1] == '/') ? "" : "/", entries[selIdx].name);
                if (entries[selIdx].isDir) {
                    snprintf(curPath, sizeof(curPath), "%s/", full);
                    scanDir(curPath);
                } else {
                    openTextFile(full, entries[selIdx].name);
                }
            }
            if (kDown & KEY_TOUCH) {
                if (tc.px >= 15 && tc.px <= 155 && tc.py >= 45 && tc.py <= 95) {
                    if (entryCount > 0) {
                        char full[320];
                        snprintf(full, sizeof(full), "%s%s%s", curPath, (curPath[strlen(curPath)-1] == '/') ? "" : "/", entries[selIdx].name);
                        if (entries[selIdx].isDir) { snprintf(curPath, sizeof(curPath), "%s/", full); scanDir(curPath); }
                        else openTextFile(full, entries[selIdx].name);
                    }
                } else if (tc.px >= 165 && tc.px <= 305 && tc.py >= 45 && tc.py <= 95) {
                    goParentDir();
                } else if (tc.px >= 15 && tc.px <= 155 && tc.py >= 105 && tc.py <= 155) {
                    startQRCamera();
                } else if (tc.px >= 165 && tc.px <= 305 && tc.py >= 105 && tc.py <= 155) {
                    if (entryCount > 0 && !entries[selIdx].isDir) {
                        char full[320];
                        snprintf(full, sizeof(full), "%s%s%s", curPath, (curPath[strlen(curPath)-1] == '/') ? "" : "/", entries[selIdx].name);
                        if (remove(full) == 0) { scanDir(curPath); snprintf(statusMsg, sizeof(statusMsg), "File deleted!"); }
                    }
                }
            }
        } else if (appMode == 1) {
            if ((kDown & KEY_B) || (kDown & KEY_TOUCH)) appMode = 0;
        } else if (appMode == 2) {
            processQRFrame();
            if ((kDown & KEY_B) || ((kDown & KEY_TOUCH) && tc.px >= 170 && tc.px <= 305 && tc.py >= 145 && tc.py <= 195)) {
                stopQRCamera();
                appMode = 0;
                scanDir(curPath);
            } else if ((kDown & KEY_TOUCH) && tc.px >= 15 && tc.px <= 155 && tc.py >= 145 && tc.py <= 195) {
                downloadOrSaveQR();
            }
        }

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TextBufClear(dynBuf);

        // --- ÉCRAN DU HAUT ---
        C2D_TargetClear(top, cBg);
        C2D_SceneBegin(top);

        if (appMode == 2 && camReady) {
            C2D_DrawImageAt(camImg, 0.0f, 0.0f, 0.5f, NULL, 1.0f, 1.0f);
            C2D_DrawRectSolid(110, 40, 0, 180, 3, cCyan);
            C2D_DrawRectSolid(110, 197, 0, 180, 3, cCyan);
            C2D_DrawRectSolid(110, 40, 0, 3, 160, cCyan);
            C2D_DrawRectSolid(287, 40, 0, 3, 160, cCyan);
        } else if (appMode == 1) {
            C2D_DrawRectSolid(0, 0, 0, 400, 24, cCard);
            C2D_Text tHead; C2D_TextParse(&tHead, dynBuf, txtTitle); C2D_TextOptimize(&tHead);
            C2D_DrawText(&tHead, C2D_WithColor, 10.0f, 5.0f, 0.5f, 0.48f, 0.48f, cGold);
            for (int i = 0; i < MAX_TXT_LINES; i++) {
                if (txtLines[i][0] == '\0') continue;
                C2D_Text tL; C2D_TextParse(&tL, dynBuf, txtLines[i]); C2D_TextOptimize(&tL);
                C2D_DrawText(&tL, C2D_WithColor, 10.0f, 30.0f + i * 18.0f, 0.5f, 0.45f, 0.45f, cWhite);
            }
        } else {
            C2D_DrawRectSolid(0, 0, 0, 400, 24, cCard);
            C2D_DrawRectSolid(0, 216, 0, 400, 24, cCard);
            C2D_Text tPath, tStat;
            C2D_TextParse(&tPath, dynBuf, curPath); C2D_TextParse(&tStat, dynBuf, statusMsg);
            C2D_TextOptimize(&tPath); C2D_TextOptimize(&tStat);
            C2D_DrawText(&tPath, C2D_WithColor, 10.0f, 5.0f, 0.5f, 0.46f, 0.46f, cGold);
            C2D_DrawText(&tStat, C2D_WithColor, 10.0f, 220.0f, 0.5f, 0.44f, 0.44f, cCyan);

            for (int i = 0; i < 8 && (scrollIdx + i) < entryCount; i++) {
                int idx = scrollIdx + i;
                float y = 28.0f + i * 23.0f;
                if (idx == selIdx) C2D_DrawRectSolid(6, y, 0, 388, 21, cSel);
                char line[80];
                if (entries[idx].isDir) snprintf(line, sizeof(line), "[DIR] %s", entries[idx].name);
                else snprintf(line, sizeof(line), "      %s (%ld B)", entries[idx].name, (long)entries[idx].size);
                C2D_Text tE; C2D_TextParse(&tE, dynBuf, line); C2D_TextOptimize(&tE);
                C2D_DrawText(&tE, C2D_WithColor, 12.0f, y + 3.0f, 0.5f, 0.46f, 0.46f, entries[idx].isDir ? cGold : cWhite);
            }
        }

        // --- ÉCRAN TACTILE DU BAS ---
        C2D_TargetClear(bot, cBg);
        C2D_SceneBegin(bot);

        if (appMode == 0) {
            C2D_Text tT, tB1, tB2, tB3, tB4, tEx;
            C2D_TextParse(&tT, dynBuf, "FileExplorer3DS");
            C2D_TextParse(&tB1, dynBuf, "OPEN / READ"); C2D_TextParse(&tB2, dynBuf, "BACK (..)");
            C2D_TextParse(&tB3, dynBuf, "QR SCANNER");  C2D_TextParse(&tB4, dynBuf, "DELETE FILE");
            C2D_TextParse(&tEx, dynBuf, "D-Pad: Move | A: Open | START: Exit");
            C2D_TextOptimize(&tT); C2D_TextOptimize(&tB1); C2D_TextOptimize(&tB2);
            C2D_TextOptimize(&tB3); C2D_TextOptimize(&tB4); C2D_TextOptimize(&tEx);

            C2D_DrawText(&tT, C2D_WithColor | C2D_AlignCenter, 160.0f, 15.0f, 0.5f, 0.58f, 0.58f, cGold);
            C2D_DrawRectSolid(15, 45, 0, 140, 50, cSel);    C2D_DrawText(&tB1, C2D_WithColor | C2D_AlignCenter, 85.0f, 62.0f, 0.5f, 0.50f, 0.50f, cWhite);
            C2D_DrawRectSolid(165, 45, 0, 140, 50, cCard);  C2D_DrawText(&tB2, C2D_WithColor | C2D_AlignCenter, 235.0f, 62.0f, 0.5f, 0.50f, 0.50f, cWhite);
            C2D_DrawRectSolid(15, 105, 0, 140, 50, cGreen); C2D_DrawText(&tB3, C2D_WithColor | C2D_AlignCenter, 85.0f, 122.0f, 0.5f, 0.50f, 0.50f, cWhite);
            C2D_DrawRectSolid(165, 105, 0, 140, 50, cRed);  C2D_DrawText(&tB4, C2D_WithColor | C2D_AlignCenter, 235.0f, 122.0f, 0.5f, 0.50f, 0.50f, cWhite);
            C2D_DrawText(&tEx, C2D_WithColor | C2D_AlignCenter, 160.0f, 195.0f, 0.5f, 0.44f, 0.44f, C2D_Color32(160,170,190,255));
        } else if (appMode == 1) {
            C2D_Text tBk; C2D_TextParse(&tBk, dynBuf, "Tap screen or press B to close reader"); C2D_TextOptimize(&tBk);
            C2D_DrawText(&tBk, C2D_WithColor | C2D_AlignCenter, 160.0f, 105.0f, 0.5f, 0.50f, 0.50f, cWhite);
        } else if (appMode == 2) {
            C2D_Text tQt, tRes, tSv, tCl;
            C2D_TextParse(&tQt, dynBuf, "QR Camera Scanner (FBI Style)");
            C2D_TextParse(&tRes, dynBuf, qrResult[0] ? qrResult : "Scanning...");
            C2D_TextParse(&tSv, dynBuf, "SAVE / DOWNLOAD");
            C2D_TextParse(&tCl, dynBuf, "CLOSE CAMERA");
            C2D_TextOptimize(&tQt); C2D_TextOptimize(&tRes); C2D_TextOptimize(&tSv); C2D_TextOptimize(&tCl);

            C2D_DrawText(&tQt, C2D_WithColor | C2D_AlignCenter, 160.0f, 18.0f, 0.5f, 0.55f, 0.55f, cCyan);
            C2D_DrawRectSolid(12, 50, 0, 296, 75, cCard);
            C2D_DrawText(&tRes, C2D_WithColor | C2D_AlignCenter, 160.0f, 75.0f, 0.5f, 0.45f, 0.45f, cGold);
            C2D_DrawRectSolid(15, 145, 0, 140, 50, cGreen); C2D_DrawText(&tSv, C2D_WithColor | C2D_AlignCenter, 85.0f, 162.0f, 0.5f, 0.46f, 0.46f, cWhite);
            C2D_DrawRectSolid(170, 145, 0, 135, 50, cRed);  C2D_DrawText(&tCl, C2D_WithColor | C2D_AlignCenter, 237.5f, 162.0f, 0.5f, 0.46f, 0.46f, cWhite);
        }

        C3D_FrameEnd(0);
    }

    stopQRCamera();
    httpcExit();
    C2D_TextBufDelete(dynBuf);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
