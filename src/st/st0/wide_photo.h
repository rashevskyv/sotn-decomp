// The 16:9 photograph keeps the last stage canvas, samples an actor-centred
// crop from it, and reveals the fire through the pieces of that same crop.
enum {
    PHOTO_WIDE_FADE = 16,
    PHOTO_WIDE_REVEAL,
    PHOTO_WIDE_BURN,
    PHOTO_HUD_FRAMES = 24,
    PHOTO_REVEAL_FRAMES = 28,
    PHOTO_BURN_FRAMES = 96,
    PHOTO_COLS = 16,
    PHOTO_ROWS = 12,
    PHOTO_PRIMS = 5 + PHOTO_COLS * PHOTO_ROWS,
};

static bool StartWidePhoto(Entity* self) {
    s32 index = g_api.AllocPrimitives(PRIM_GT4, PHOTO_PRIMS);
    if (index < 0) {
        return false;
    }
    InitializeEntity(g_EInit3DObject);
    self->flags |= FLAG_HAS_PRIMS;
    self->primIndex = index;
    self->ext.cutscenePhoto.prim = &g_PrimBuf[index];
    for (Primitive* p = &g_PrimBuf[index]; p; p = p->next) {
        p->drawMode = DRAW_HIDE;
    }
    self->poseTimer = 0;
    self->step = PHOTO_WIDE_FADE;
    return true;
}

static bool CaptureWidePhoto(Entity* self) {
    ET_CutscenePhotograph* shot = &self->ext.cutscenePhoto;
    RECT* frame = &g_CurrentBuffer->disp.disp;
    PsyzRect area = Psyz_VideoGetDrawArea();
    s32 viewW = area.ex - area.sx;
    s32 viewH = area.ey - area.sy;
    s32 playerX = PLAYER.posX.i.hi + g_cameraOffsetX;
    s32 bossX = self->posX.i.hi + g_cameraOffsetX;
    s32 playerY = PLAYER.posY.i.hi + g_cameraOffsetY;
    s32 bossY = self->posY.i.hi + g_cameraOffsetY;

    if (viewW < 256 || viewH < 192) {
        return false;
    }
    MoveImage(frame, 0x300, 0);
    DrawSync(0);
    if (!Psyz_VideoKeepCanvas(frame->x, frame->y, 0x300, 0, 256, 240)) {
        return false;
    }

    s32 separation = MAX(playerX, bossX) - MIN(playerX, bossX);
    shot->width = CLAMP(separation + 66, 152,
                        MIN(viewW - 20, (viewH - 16) * 4 / 3));
    shot->height = shot->width * 3 / 4;
    s32 x = CLAMP((playerX + bossX - shot->width) / 2, area.sx,
                  area.ex - shot->width);
    s32 y = CLAMP((playerY + bossY - shot->height) / 2 - 28, area.sy,
                  area.ey - shot->height);
    shot->focusX = x + shot->width / 2;
    shot->focusY = y + shot->height / 2;
    shot->u0 = (x - area.sx) * 255 / viewW;
    shot->u1 = (x + shot->width - area.sx) * 255 / viewW;
    shot->v0 = (y - area.sy) * 239 / viewH;
    shot->v1 = (y + shot->height - area.sy) * 239 / viewH;
    return true;
}

static void WidePhotoRect(Primitive* p, s32 x, s32 y, s32 w, s32 h,
                          s32 rg, s32 b) {
    p->x0 = p->x2 = x;
    p->x1 = p->x3 = x + w;
    p->y0 = p->y1 = y;
    p->y2 = p->y3 = y + h;
    p->r0 = p->g0 = rg;
    p->b0 = b;
    LOW(p->r1) = LOW(p->r2) = LOW(p->r3) = LOW(p->r0);
}

static s32 WidePhotoEase(s32 ticks, s32 frames) {
    s32 t = MIN(ticks * 256 / frames, 256);
    return t * t * (768 - 2 * t) / 65536;
}

// Quads that sample the kept canvas are placed in framebuffer coordinates:
// 256x240 spans the whole wide canvas (the screen melt uses the same rule).
static void WidePhotoCanvasRect(
    Primitive* p, s32 x, s32 y, s32 w, s32 h, s32 rg, s32 b) {
    PsyzRect area = Psyz_VideoGetDrawArea();
    s32 viewW = area.ex - area.sx;
    s32 viewH = area.ey - area.sy;
    s32 cx = (x - area.sx) * 256 / viewW;
    s32 cy = (y - area.sy) * 240 / viewH;
    WidePhotoRect(p, cx, cy, (x + w - area.sx) * 256 / viewW - cx,
                  (y + h - area.sy) * 240 / viewH - cy, rg, b);
}

static void DrawWidePhoto(Entity* self, s32 reveal, s32 burn) {
    ET_CutscenePhotograph* shot = &self->ext.cutscenePhoto;
    Primitive* p = shot->prim;
    s32 glide = burn < 0 ? 0 : WidePhotoEase(burn, PHOTO_BURN_FRAMES);
    s32 w = MAX(shot->width * (reveal + glide / 12) / 256, 8);
    s32 h = MAX(shot->height * (reveal + glide / 12) / 256, 6);
    s32 x = shot->focusX + (128 - shot->focusX) * glide / 256 - w / 2;
    s32 y = shot->focusY + (120 - shot->focusY) * glide / 256 - h / 2;
    s32 tone = MIN(reveal, 255);
    s32 trim = burn < 0 ? 0 : MIN(burn * 6, 256);

    p->type = PRIM_G4;
    WidePhotoRect(p, -g_WideX, -16, 256 + 2 * g_WideX, 272, tone, tone);
    p->drawMode = DRAW_ABSPOS;
    if (tone < 255) {
        p->drawMode |= DRAW_UNK_40 | DRAW_TPAGE | DRAW_TRANSP;
    } else {
        WidePhotoRect(p, -g_WideX, -16, 256 + 2 * g_WideX, 272, 0, 0);
    }
    p->priority = 0x1F8;

    for (s32 side = 0; side < 4; side++) {
        p = p->next;
        bool horizontal = side < 2;
        s32 bx = horizontal ? x - 2 : x + (side == 2 ? -2 : w);
        s32 by = horizontal ? y + (side == 0 ? -2 : h) : y;
        s32 length = (horizontal ? w + 4 : h) * (256 - trim) / 256;
        p->type = PRIM_G4;
        WidePhotoRect(p, bx, by, horizontal ? length : 2,
                      horizontal ? 2 : length, 0xEE, 0xD4);
        p->drawMode = length ? DRAW_ABSPOS : DRAW_HIDE;
        p->priority = 0x1FB;
    }

    for (s32 row = 0; row < PHOTO_ROWS; row++) {
        for (s32 col = 0; col < PHOTO_COLS; col++) {
            p = p->next;
            s32 tx = x + col * w / PHOTO_COLS;
            s32 ty = y + row * h / PHOTO_ROWS;
            s32 tw = x + (col + 1) * w / PHOTO_COLS - tx;
            s32 th = y + (row + 1) * h / PHOTO_ROWS - ty;
            s32 edge = MIN(MIN(col, PHOTO_COLS - 1 - col),
                           MIN(row, PHOTO_ROWS - 1 - row));
            s32 age = burn - edge * 10 - (col * 37 + row * 23 + col * row) % 31;
            s32 light = 0x80 - CLAMP(age, 0, 16) * 8;
            if (age == 0 && !(col & 1) && !(row & 1)) {
                Entity* fire = AllocEntity(self + 1, &g_Entities[256]);
                if (fire != NULL) {
                    CreateEntityFromCurrentEntity(E_ID(PHOTOGRAPH_FIRE), fire);
                    fire->posX.i.hi = tx + tw / 2 - g_cameraOffsetX;
                    fire->posY.i.hi = ty + th / 2 - g_cameraOffsetY;
                    fire->params = 0;
                    fire->facingLeft = (row + col) & 1;
                }
            }
            p->type = PRIM_GT4;
            p->tpage = 0x10C;
            p->u0 = p->u2 = shot->u0 +
                            col * (shot->u1 - shot->u0) / PHOTO_COLS;
            p->u1 = p->u3 = shot->u0 +
                            (col + 1) * (shot->u1 - shot->u0) / PHOTO_COLS;
            p->v0 = p->v1 = shot->v0 +
                            row * (shot->v1 - shot->v0) / PHOTO_ROWS;
            p->v2 = p->v3 = shot->v0 +
                            (row + 1) * (shot->v1 - shot->v0) / PHOTO_ROWS;
            // the edge of a hole glows orange before it turns black
            WidePhotoCanvasRect(p, tx, ty, tw, th, light, light);
            if (light < 0x80) {
                p->r0 = p->r1 = p->r2 = p->r3 = MIN(light * 2, 0x80);
                p->b0 = p->b1 = p->b2 = p->b3 = light / 3;
            }
            p->priority = 0x1FC;
            p->drawMode = light ? DRAW_ABSPOS | DRAW_COLORS : DRAW_HIDE;
        }
    }
}

static void UpdateWidePhoto(Entity* self) {
    switch (self->step) {
    case PHOTO_WIDE_FADE:
        if (self->poseTimer <= PHOTO_HUD_FRAMES) {
            Wide_SetPhotoHudFade(0x80 -
                                 self->poseTimer * 0x80 / PHOTO_HUD_FRAMES);
            self->poseTimer++;
            return;
        }
        if (!CaptureWidePhoto(self)) {
            self->step = 1; // use the stock photograph if the canvas is lost
            return;
        }
        D_8003C744 = 5;
        g_api.PlaySfx(SFX_EXPLODE_A);
        self->step = PHOTO_WIDE_REVEAL;
        self->poseTimer = 0;
        // fallthrough
    case PHOTO_WIDE_REVEAL:
        Wide_SetPhotoFlash(MAX(0x70 - self->poseTimer * 12, 0));
        DrawWidePhoto(self, WidePhotoEase(self->poseTimer, PHOTO_REVEAL_FRAMES),
                      -1);
        if (++self->poseTimer > PHOTO_REVEAL_FRAMES) {
            for (Entity* e = &g_Entities[1]; e < &g_Entities[256]; e++) {
                if (e != self) {
                    DestroyEntity(e);
                }
            }
            PLAYER.animSet = 0;
            self->poseTimer = 0;
            self->step = PHOTO_WIDE_BURN;
            g_api.PlaySfx(SFX_BURNING_PHOTOGRAPH);
        }
        break;
    case PHOTO_WIDE_BURN:
        DrawWidePhoto(self, 256, self->poseTimer);
        if (++self->poseTimer >= PHOTO_BURN_FRAMES + 8) {
            g_GameEngineStep = Engine_10;
            g_MenuStep = 0;
        }
        break;
    }
}
