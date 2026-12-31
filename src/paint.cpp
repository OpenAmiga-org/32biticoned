
#include <stdlib.h>
#include <string.h>
#include "gui.h"
#include <stdio.h>
#include <graphics/rastport.h>
#include <graphics/rpattr.h>
#include <libraries/Picasso96.h>
#include <proto/graphics.h>
#include <proto/exec.h>
#include <proto/Picasso96API.h>
#include <devices/input.h>
#include <interfaces/input.h>

#define min(a,b) ((a)<(b)?(a):(b))
#define max(a,b) ((a)>(b)?(a):(b))
#define abs(a) ((a)>=0?(a):-(a))

extern struct RastPort arearp;

/* Frees an undo step and what it holds. */
void FreeOperation(struct Node *node)
{
    free(((struct Operation *)node)->pixels);
    free(((struct Operation *)node)->textold);
    free(((struct Operation *)node)->textnew);
    IExec->FreeMem(node, sizeof(struct Operation));
}


void CGUI :: CopyARGBToAlpha()
{
    struct RenderInfo ri={NULL, 256*4, 0, RGBFB_A8R8G8B8};
    ULONG *mem;
    struct RastPort rp;
    int x, y;

    IGraphics->InitRastPort(&rp);
    if ((ri.Memory = malloc(256*4*256)) == NULL)
        return;
    rp.BitMap = m_proj->GetBitMap(m_state);
    IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, 256, 256);
    mem = (ULONG *)ri.Memory;
    for (y = 0; y < 256; y++)
        for (x = 0; x < 256; x++)
            mem[y * 256 + x] = (mem[y * 256 + x] >> 24) * 0x00010101;
    rp.BitMap = m_proj->GetAlphaBitMap(m_state);
    IP96->p96WritePixelArray(&ri, 0, 0, &rp, 0, 0, 256, 256);
    free(ri.Memory);
}

void CGUI :: CopyAlphaToARGB()
{
    struct RenderInfo ri[2]={{NULL, 256*4, 0, RGBFB_A8R8G8B8}, {NULL, 256*4, 0, RGBFB_A8R8G8B8}};
    ULONG *src, *dest;
    struct RastPort rp;
    int x, y;

    IGraphics->InitRastPort(&rp);
    ri[0].Memory = malloc(256*4*256);
    ri[1].Memory = malloc(256*4*256);
    if (ri[0].Memory == NULL || ri[1].Memory == NULL)
    {
        free(ri[0].Memory);
        free(ri[1].Memory);
        return;
    }
    rp.BitMap = m_proj->GetAlphaBitMap(m_state);
    IP96->p96ReadPixelArray(&ri[0], 0, 0, &rp, 0, 0, 256, 256);
    rp.BitMap = m_proj->GetBitMap(m_state);
    IP96->p96ReadPixelArray(&ri[1], 0, 0, &rp, 0, 0, 256, 256);
    src = (ULONG *)ri[0].Memory;
    dest = (ULONG *)ri[1].Memory;
    for (y = 0; y < 256; y++)
        for (x = 0; x < 256; x++)
            dest[y * 256 + x] = (src[y * 256 + x] << 24) | (dest[y * 256 + x] & 0x00FFFFFF);
    rp.BitMap = m_proj->GetBitMap(m_state);
    IP96->p96WritePixelArray(&ri[1], 0, 0, &rp, 0, 0, 256, 256);
    free(ri[0].Memory);
    free(ri[1].Memory);
    m_proj->FxDirty(m_proj->GetCurLayer());
}

void CGUI :: Redo()
{
    struct Operation *op;
    struct RastPort rp, alpharp, *currp;
    int radius[2];
    int i, j;

    BOOL fxmark = FALSE, textmark = FALSE /* the layers drawn again */, hadfx = m_proj->LayerHasFx(m_proj->GetCurLayer());
    BOOL hadown = m_proj->HasOwnFx(m_proj->GetCurLayer());

    CancelStroke();
    IGraphics->InitRastPort(&rp);
    IGraphics->InitRastPort(&alpharp);
    rp.BitMap = m_proj->GetBitMap(m_state);
    alpharp.BitMap = m_proj->GetAlphaBitMap(m_state);
    if (m_currentop[m_state] == NULL)
    {
        if (IsListEmpty(&m_undobuffer[m_state]))
        {
            return;
        }
        m_currentop[m_state] = (struct Operation *)m_undobuffer[m_state].lh_TailPred;
    }
    else if (m_currentop[m_state] == (struct Operation *)m_undobuffer[m_state].lh_Head)
    {
        return;
    }
    else
    {
        m_currentop[m_state] = (struct Operation *)m_currentop[m_state]->node.ln_Pred;
    }
    MarkChanged();
    for (op = (struct Operation *)m_currentop[m_state]; (op != (struct Operation *)m_undobuffer[m_state].lh_Head) && (op->mode != OP_CHECKPOINT); op = (struct Operation *)op->node.ln_Pred)
    {
        if (op->alphamode == 0)
        {
            currp = &rp;
            arearp.BitMap = m_proj->GetBitMap(m_state);
        }
        else
        {
            currp = &alpharp;
            arearp.BitMap = m_proj->GetAlphaBitMap(m_state);
        }
        switch (op->mode)
        {
        case OP_FREEHAND: case OP_LINE:
            IGraphics->SetRPAttrs(currp, RPTAG_APenColor, op->color, TAG_DONE);
            IGraphics->Move(currp, op->startx, op->starty);
            IGraphics->Draw(currp, op->endx, op->endy);
            if (op->alphamode == 0)
            {
                IGraphics->SetRPAttrs(&alpharp, RPTAG_APenColor, (op->color >> 24) * 0x00010101, TAG_DONE);
                IGraphics->Move(&alpharp, op->startx, op->starty);
                IGraphics->Draw(&alpharp, op->endx, op->endy);
            }
            break;
        case OP_POINTS:
            IGraphics->SetRPAttrs(currp, RPTAG_APenColor, op->color, TAG_DONE);
            IGraphics->WritePixel(currp, op->startx, op->starty);
            if (op->alphamode == 0)
            {
                IGraphics->SetRPAttrs(&alpharp, RPTAG_APenColor, (op->color >> 24) * 0x00010101, TAG_DONE);
                IGraphics->WritePixel(&alpharp, op->startx, op->starty);
            }
            break;
        case OP_RECTANGLE:
            IGraphics->SetRPAttrs(currp, RPTAG_APenColor, op->color, TAG_DONE);
            IGraphics->Move(currp, op->startx, op->starty);
            IGraphics->Draw(currp, op->endx, op->starty);
            IGraphics->Draw(currp, op->endx, op->endy);
            IGraphics->Draw(currp, op->startx, op->endy);
            IGraphics->Draw(currp, op->startx, op->starty);
            if (op->alphamode == 0)
            {
                IGraphics->SetRPAttrs(&alpharp, RPTAG_APenColor, (op->color >> 24) * 0x00010101, TAG_DONE);
                IGraphics->Move(&alpharp, op->startx, op->starty);
                IGraphics->Draw(&alpharp, op->endx, op->starty);
                IGraphics->Draw(&alpharp, op->endx, op->endy);
                IGraphics->Draw(&alpharp, op->startx, op->endy);
                IGraphics->Draw(&alpharp, op->startx, op->starty);
            }
            break;
        case OP_FILLED_RECTANGLE:
            IGraphics->SetRPAttrs(currp, RPTAG_APenColor, op->color, TAG_DONE);
            IGraphics->RectFill(currp, min(op->startx, op->endx), min(op->starty, op->endy), max(op->startx, op->endx), max(op->starty, op->endy));
            if (op->alphamode == 0)
            {
                IGraphics->SetRPAttrs(&alpharp, RPTAG_APenColor, (op->color >> 24) * 0x00010101, TAG_DONE);
                IGraphics->RectFill(&alpharp, min(op->startx, op->endx), min(op->starty, op->endy), max(op->startx, op->endx), max(op->starty, op->endy));
            }
            break;
        case OP_ELLIPSE:
            radius[0] = abs(op->endx - op->startx);
            radius[1] = abs(op->endy - op->starty);
            IGraphics->SetRPAttrs(currp, RPTAG_APenColor, op->color, TAG_DONE);
            IGraphics->DrawEllipse(currp, op->startx, op->starty, radius[0], radius[1]);
            if (op->alphamode == 0)
            {
                IGraphics->SetRPAttrs(&alpharp, RPTAG_APenColor, (op->color >> 24) * 0x00010101, TAG_DONE);
                IGraphics->DrawEllipse(&alpharp, op->startx, op->starty, radius[0], radius[1]);
            }
            break;
        case OP_FILLED_POLYGON:
            IGraphics->SetRPAttrs(&arearp, RPTAG_APenColor, op->color, TAG_DONE);
            if (op->polycount != 0)
            {
                IGraphics->AreaMove(&arearp, op->startx, op->starty);
                IGraphics->Move(&arearp, op->startx, op->starty);
                for (i = 1; i <= op->polycount; i++)
                {
                    IGraphics->Draw(&arearp, op->polyx[i], op->polyy[i]);
                    IGraphics->AreaDraw(&arearp, op->polyx[i], op->polyy[i]);
                }
                IGraphics->AreaEnd(&arearp);
                if (op->alphamode == 0)
                {
                    arearp.BitMap = m_proj->GetAlphaBitMap(m_state);
                    IGraphics->SetRPAttrs(&arearp, RPTAG_APenColor, (op->color >> 24) * 0x00010101, TAG_DONE);
                    IGraphics->AreaMove(&arearp, op->startx, op->starty);
                    IGraphics->Move(&arearp, op->startx, op->starty);
                    for (j = 1; j <= op->polycount; j++)
                    {
                        IGraphics->Draw(&arearp, op->polyx[j], op->polyy[j]);
                        IGraphics->AreaDraw(&arearp, op->polyx[j], op->polyy[j]);
                    }
                    IGraphics->AreaEnd(&arearp);
                }
            }
            break;
        case OP_CLEAR:
            IP96->p96RectFill(&rp, 0, 0, 255, 255, 0);
            IP96->p96RectFill(&alpharp, 0, 0, 255, 255, 0);
            break;
        case OP_IMAGE:
            WriteRegion(op->pixels, op->endx, op->startx, op->starty, op->endx, op->endy);
            break;
        case OP_MOVE:
            m_proj->MoveImage(m_state, op->startx, op->starty);
            break;
        case OP_PLACE:
            PlaceShared(op->startx, op->starty);
            textmark = TRUE;
            break;
        case OP_EFFECTS:
            m_proj->SetLayerFx(m_proj->GetCurLayer(), m_state, &op->fxnew);
            fxmark = TRUE;
            break;
        case OP_TEXT:
            /* Drawn again: the same pixels (or the last ones, when the
               font is gone). */
            m_proj->SetLayerText(m_proj->GetCurLayer(), m_state, op->textnew);
            m_proj->RenderText(m_proj->GetCurLayer(), m_state);
            textmark = TRUE;
            break;
        }
    }
    m_currentop[m_state] = op;
    CopyAlphaToARGB();
    m_begin = FALSE;
    if ((fxmark && (m_proj->LayerHasFx(m_proj->GetCurLayer()) != hadfx ||
        m_proj->HasOwnFx(m_proj->GetCurLayer()) != hadown)) || textmark)
        LayersChanged();
}

void CGUI :: Undo()
{
    struct Operation *op, *checkpoint;
    struct RastPort rp, alpharp, *currp;
    int radius[2];
    int i, j;

    BOOL hadfx, hadtext;    /* the layer list's "fx" and "text" may change */
    BOOL hadown, placed = FALSE;    /* a shared layer moved */

    CancelStroke();
    /* A polygon being drawn is what is undone. */
    if (PolyTool() && m_begin)
    {
        EndPolygon();
        return;
    }
    if (m_currentop[m_state] == NULL || m_undobm[m_state] == NULL)
        return;
    hadfx = m_proj->LayerHasFx(m_proj->GetCurLayer());
    hadown = m_proj->HasOwnFx(m_proj->GetCurLayer());
    hadtext = m_proj->IsText(m_proj->GetCurLayer(), m_state);
    MarkChanged();
    IGraphics->InitRastPort(&rp);
    IGraphics->InitRastPort(&alpharp);
    rp.BitMap = m_proj->GetBitMap(m_state);
    alpharp.BitMap = m_proj->GetAlphaBitMap(m_state);
    /* A shared layer's pixels are its file's (perhaps read again or moved
       since): only its effects here are undone. */
    if (!m_proj->IsShared(m_proj->GetCurLayer()))
    {
        IGraphics->BltBitMap(m_undobm[m_state], 0, 0, m_proj->GetBitMap(m_state), 0, 0, 256, 256, 0xC0, 0xFF, NULL);
        CopyARGBToAlpha();
    }
    UndoBaseEffects();
    UndoBaseText();
    checkpoint = (struct Operation *)m_currentop[m_state]->node.ln_Succ;
    while (checkpoint->node.ln_Succ != NULL)
    {
        if (checkpoint->mode == OP_CHECKPOINT)
            break;
        checkpoint = (struct Operation *)checkpoint->node.ln_Succ;
    }
    /* A shared layer moved: back by as much. Not to where it was: its
       place is the same in both images, and the other's steps stay. */
    for (op = m_currentop[m_state]; op != checkpoint; op = (struct Operation *)op->node.ln_Succ)
        if (op->mode == OP_PLACE)
        {
            PlaceShared(-op->startx, -op->starty);
            placed = TRUE;
        }
    m_currentop[m_state] = checkpoint;
    if (checkpoint->node.ln_Succ == NULL)
    {
        m_currentop[m_state] = NULL;
        /* A text layer's name follows its text: shown again. */
        if (m_proj->LayerHasFx(m_proj->GetCurLayer()) != hadfx || hadtext || placed ||
            m_proj->HasOwnFx(m_proj->GetCurLayer()) != hadown ||
            m_proj->IsTextLayer(m_proj->GetCurLayer()))
            LayersChanged();
        return;
    }
    for (op = (struct Operation *)m_undobuffer[m_state].lh_TailPred; op != m_currentop[m_state]; op = (struct Operation *)op->node.ln_Pred)
    {
        if (op->alphamode == 0)
        {
            currp = &rp;
            arearp.BitMap = m_proj->GetBitMap(m_state);
        }
        else
        {
            currp = &alpharp;
            arearp.BitMap = m_proj->GetAlphaBitMap(m_state);
        }
        switch (op->mode)
        {
        case OP_FREEHAND: case OP_LINE:
            IGraphics->SetRPAttrs(currp, RPTAG_APenColor, op->color, TAG_DONE);
            IGraphics->Move(currp, op->startx, op->starty);
            IGraphics->Draw(currp, op->endx, op->endy);
            if (op->alphamode == 0)
            {
                IGraphics->SetRPAttrs(&alpharp, RPTAG_APenColor, (op->color >> 24) * 0x00010101, TAG_DONE);
                IGraphics->Move(&alpharp, op->startx, op->starty);
                IGraphics->Draw(&alpharp, op->endx, op->endy);
            }
            break;
        case OP_POINTS:
            IGraphics->SetRPAttrs(currp, RPTAG_APenColor, op->color, TAG_DONE);
            IGraphics->WritePixel(currp, op->startx, op->starty);
            if (op->alphamode == 0)
            {
                IGraphics->SetRPAttrs(&alpharp, RPTAG_APenColor, (op->color >> 24) * 0x00010101, TAG_DONE);
                IGraphics->WritePixel(&alpharp, op->startx, op->starty);
            }
            break;
        case OP_RECTANGLE:
            IGraphics->SetRPAttrs(currp, RPTAG_APenColor, op->color, TAG_DONE);
            IGraphics->Move(currp, op->startx, op->starty);
            IGraphics->Draw(currp, op->endx, op->starty);
            IGraphics->Draw(currp, op->endx, op->endy);
            IGraphics->Draw(currp, op->startx, op->endy);
            IGraphics->Draw(currp, op->startx, op->starty);
            if (op->alphamode == 0)
            {
                IGraphics->SetRPAttrs(&alpharp, RPTAG_APenColor, (op->color >> 24) * 0x00010101, TAG_DONE);
                IGraphics->Move(&alpharp, op->startx, op->starty);
                IGraphics->Draw(&alpharp, op->endx, op->starty);
                IGraphics->Draw(&alpharp, op->endx, op->endy);
                IGraphics->Draw(&alpharp, op->startx, op->endy);
                IGraphics->Draw(&alpharp, op->startx, op->starty);
            }
            break;
        case OP_FILLED_RECTANGLE:
            IGraphics->SetRPAttrs(currp, RPTAG_APenColor, op->color, TAG_DONE);
            IGraphics->RectFill(currp, min(op->startx, op->endx), min(op->starty, op->endy), max(op->startx, op->endx), max(op->starty, op->endy));
            if (op->alphamode == 0)
            {
                IGraphics->SetRPAttrs(&alpharp, RPTAG_APenColor, (op->color >> 24) * 0x00010101, TAG_DONE);
                IGraphics->RectFill(&alpharp, min(op->startx, op->endx), min(op->starty, op->endy), max(op->startx, op->endx), max(op->starty, op->endy));
            }
            break;
        case OP_ELLIPSE:
            radius[0] = abs(op->endx - op->startx);
            radius[1] = abs(op->endy - op->starty);
            IGraphics->SetRPAttrs(currp, RPTAG_APenColor, op->color, TAG_DONE);
            IGraphics->DrawEllipse(currp, op->startx, op->starty, radius[0], radius[1]);
            if (op->alphamode == 0)
            {
                IGraphics->SetRPAttrs(&alpharp, RPTAG_APenColor, (op->color >> 24) * 0x00010101, TAG_DONE);
                IGraphics->DrawEllipse(&alpharp, op->startx, op->starty, radius[0], radius[1]);
            }
            break;
        case OP_FILLED_POLYGON:
            IGraphics->SetRPAttrs(&arearp, RPTAG_APenColor, op->color, TAG_DONE);
            if (op->polycount != 0)
            {
                IGraphics->AreaMove(&arearp, op->startx, op->starty);
                IGraphics->Move(&arearp, op->startx, op->starty);
                for (i = 1; i <= op->polycount; i++)
                {
                    IGraphics->Draw(&arearp, op->polyx[i], op->polyy[i]);
                    IGraphics->AreaDraw(&arearp, op->polyx[i], op->polyy[i]);
                }
                IGraphics->AreaEnd(&arearp);
                if (op->alphamode == 0)
                {
                    arearp.BitMap = m_proj->GetAlphaBitMap(m_state);
                    IGraphics->SetRPAttrs(&arearp, RPTAG_APenColor, (op->color >> 24) * 0x00010101, TAG_DONE);
                    IGraphics->AreaMove(&arearp, op->startx, op->starty);
                    IGraphics->Move(&arearp, op->startx, op->starty);
                    for (j = 1; j <= op->polycount; j++)
                    {
                        IGraphics->Draw(&arearp, op->polyx[j], op->polyy[j]);
                        IGraphics->AreaDraw(&arearp, op->polyx[j], op->polyy[j]);
                    }
                    IGraphics->AreaEnd(&arearp);
                }
            }
            break;
        case OP_CLEAR:
            IP96->p96RectFill(&rp, 0, 0, 255, 255, 0);
            IP96->p96RectFill(&alpharp, 0, 0, 255, 255, 0);
            break;
        case OP_IMAGE:
            WriteRegion(op->pixels, op->endx, op->startx, op->starty, op->endx, op->endy);
            break;
        case OP_MOVE:
            m_proj->MoveImage(m_state, op->startx, op->starty);
            break;
        case OP_EFFECTS:
            m_proj->SetLayerFx(m_proj->GetCurLayer(), m_state, &op->fxnew);
            break;
        case OP_TEXT:
            m_proj->SetLayerText(m_proj->GetCurLayer(), m_state, op->textnew);
            m_proj->RenderText(m_proj->GetCurLayer(), m_state);
            break;
        }
    }
    CopyAlphaToARGB();
    m_begin = FALSE;
    if (m_proj->LayerHasFx(m_proj->GetCurLayer()) != hadfx || hadtext || placed ||
            m_proj->HasOwnFx(m_proj->GetCurLayer()) != hadown ||
        m_proj->IsTextLayer(m_proj->GetCurLayer()))
        LayersChanged();
}

/* The effects the undo list starts from (what its pixels in m_undobm
   had): those before the oldest effects step in it; with none in it,
   the effects have not changed since and are left as they are. */
void CGUI :: UndoBaseEffects()
{
    struct Operation *op;

    for (op = (struct Operation *)m_undobuffer[m_state].lh_TailPred; op->node.ln_Pred != NULL;
        op = (struct Operation *)op->node.ln_Pred)
        if (op->mode == OP_EFFECTS)
        {
            m_proj->SetLayerFx(m_proj->GetCurLayer(), m_state, &op->fxold);
            return;
        }
}

/* The same for the text: its pixels are in m_undobm already. */
void CGUI :: UndoBaseText()
{
    struct Operation *op;

    for (op = (struct Operation *)m_undobuffer[m_state].lh_TailPred; op->node.ln_Pred != NULL;
        op = (struct Operation *)op->node.ln_Pred)
        if (op->mode == OP_TEXT)
        {
            m_proj->SetLayerText(m_proj->GetCurLayer(), m_state, op->textold);
            return;
        }
}

static struct TextParams *CopyText(const struct TextParams *t, BOOL *ok)
{
    struct TextParams *c;

    if (t == NULL)
        return NULL;
    if ((c = (struct TextParams *)malloc(sizeof(*c))) == NULL)
        *ok = FALSE;
    else
        *c = *t;
    return c;
}

int CGUI :: StoreText(int state, const struct TextParams *t, BOOL step)
{
    struct Operation *op;
    int cur = m_proj->GetCurLayer(), oldstate = m_state, err;
    BOOL ok = TRUE;
    struct TextParams *old;

    if ((op = (struct Operation *)IExec->AllocMem(sizeof(struct Operation), MEMF_CLEAR|MEMF_SHARED)) == NULL)
        return 2;
    op->mode = OP_TEXT;
    old = m_proj->GetLayer(cur)->text[state];
    op->textold = CopyText(old, &ok);
    op->textnew = CopyText(t, &ok);
    if (!ok || !m_proj->SetLayerText(cur, state, t))
    {
        FreeOperation((struct Node *)op);
        return 2;
    }
    /* Drawn first: a font that cannot be opened changes nothing. */
    if ((err = m_proj->RenderText(cur, state)) != 0)
    {
        m_proj->SetLayerText(cur, state, op->textold);
        FreeOperation((struct Node *)op);
        return err;
    }
    m_state = state;
    MarkChanged();
    FlushTop();
    IExec->AddHead(&m_undobuffer[m_state], (struct Node *)op);
    m_currentop[m_state] = op;
    if (step)
        StoreCheckpoint();
    m_state = oldstate;
    return 0;
}

void CGUI :: CopyBuffer(int state)
{
    if (m_undobm[state] == NULL)
        return;
    IGraphics->BltBitMap(m_proj->GetBitMap(state), 0, 0, m_undobm[state], 0, 0, 256, 256, 0xC0, 0xFF, NULL);
    FlushBuffer(state);
}

void CGUI :: FlushTop()
{
    struct Node *node, *prev;

    node = (struct Node *)m_currentop[m_state];
    if (node == NULL)
    {
        FlushBuffer(m_state);
        return;
    }
    prev = node->ln_Pred;
    while (prev->ln_Pred != NULL)
    {
        IExec->Remove(node);
        FreeOperation(node);
        node = prev;
        prev = prev->ln_Pred;
    }
}

void CGUI :: FlushBuffer(int state)
{
    struct Node *node, *next;
    struct Operation *op;

    m_currentop[state] = NULL;
    node = m_undobuffer[state].lh_Head;
    next = node->ln_Succ;
    while (next != NULL)
    {
        op = (struct Operation *)node;
        //printf("Operation: %d (%3d/%3d)-(%3d/%3d) Color: $%08X\n", op->mode, op->startx, op->starty, op->endx, op->endy, op->color);
        //if (op == m_currentop[state])
            //printf("Above is current.\n");
        IExec->Remove(node);
        FreeOperation(node);
        node = next;
        next = next->ln_Succ;
    }
}

void CGUI :: StoreOperation(int mode, int32 sx, int32 sy, int32 ex, int32 ey, uint32 color)
{
    struct Operation *op;

    /* Strokes and shapes were shown by RedrawIconPart, which marked the
       part of the effects they change; Clear changes everything. */
    if (mode == OP_CLEAR)
        MarkChanged();
    else
        MarkEdited();

    op = (struct Operation *)m_undobuffer[m_state].lh_Head;
    if (op->mode == mode && op->startx == sx && op->starty == sy && op->endx == ex && op->endy == ey && op->color == color)
        return;
    if ((op = (struct Operation *)IExec->AllocMem(sizeof(struct Operation), MEMF_CLEAR|MEMF_SHARED)) != NULL)
    {
        op->mode = mode;
        op->startx = sx;
        op->starty = sy;
        op->endx = ex;
        op->endy = ey;
        if (m_alphamode)
            op->color = (color >> 24) * 0x00010101;
        else
            op->color = color;
        op->alphamode = m_alphamode;
        FlushTop();
        IExec->AddHead(&m_undobuffer[m_state], (struct Node *)op);
        m_currentop[m_state] = op;
    }
}

void CGUI :: StorePolygon()
{
    struct Operation *op;
    int i;
    MarkChanged();

    if ((op = (struct Operation *)IExec->AllocMem(sizeof(struct Operation), MEMF_CLEAR|MEMF_SHARED)) != NULL)
    {
        op->mode = OP_FILLED_POLYGON;
        op->startx = m_startx;
        op->starty = m_starty;
        op->endx = m_endx;
        op->endy = m_endy;
        op->polycount = m_polycount;
        for (i = 0; i <= m_polycount; i++)
        {
            op->polyx[i] = m_polyx[i];
            op->polyy[i] = m_polyy[i];
        }
        if (m_alphamode)
            op->color = (m_color >> 24) * 0x00010101;
        else
            op->color = m_color;
        op->alphamode = m_alphamode;
        FlushTop();
        IExec->AddHead(&m_undobuffer[m_state], (struct Node *)op);
        m_currentop[m_state] = op;
    }
}

void CGUI :: StoreTemp()
{
    struct BitMap *curbm;

    if (m_proj == NULL)
        return;
    if (m_alphamode == 0)
        curbm = m_proj->GetBitMap(m_state);
    else
        curbm = m_proj->GetAlphaBitMap(m_state);
    IGraphics->BltBitMap(curbm, 0, 0, m_tempbm, 0, 0, 256, 256, 0xC0, 0xFF, NULL);
}

void CGUI :: RestoreTemp()
{
    struct BitMap *curbm;

    if (m_proj == NULL)
        return;
    if (PolyTool())
    {
        if (!m_begin)
            return;
        if (m_alphamode == 0)
            curbm = m_proj->GetBitMap(m_state);
        else
            curbm = m_proj->GetAlphaBitMap(m_state);
        IGraphics->BltBitMap(m_tempbm, 0, 0, curbm, 0, 0, 256, 256, 0xC0, 0xFF, NULL);
        /* PolygonShow wrote both, the colours and the alpha. */
        if (m_alphamode)
            CopyAlphaToARGB();
        else
            CopyARGBToAlpha();
        m_proj->FxDirty(m_proj->GetCurLayer());
        m_begin = FALSE;
        /* Off the screen too, whoever dropped it. */
        PostRedraw();
    }
}

void CGUI :: CreateFilledPolygon()
{
    int i;

    if (m_polycount != 0)
    {
        IGraphics->AreaMove(&arearp, m_startx, m_starty);
        for (i = 1; i <= m_polycount; i++)
            IGraphics->AreaDraw(&arearp, m_polyx[i], m_polyy[i]);
        IGraphics->AreaEnd(&arearp);
        StoreTemp();
        RedrawIconPart(0, 0, m_proj->GetWidth() - 1, m_proj->GetHeight() - 1);
    }
}

void CGUI :: StoreCheckpoint()
{
    struct Operation *op;

    if ((op = (struct Operation *)IExec->AllocMem(sizeof(struct Operation), MEMF_CLEAR|MEMF_SHARED)) != NULL)
    {
        op->mode = OP_CHECKPOINT;
        FlushTop();
        IExec->AddHead(&m_undobuffer[m_state], (struct Node *)op);
        m_currentop[m_state] = op;
    }
}

/* The qualifier keys held now, as input.device has them: the view's
   IDCMPUPDATE message carries none. */
uint32 HeldKeys()
{
    struct MsgPort *port;
    struct IORequest *io;
    struct InputIFace *iinput;
    uint32 keys = 0;

    if ((port = (struct MsgPort *)IExec->AllocSysObject(ASOT_PORT, NULL)) == NULL)
        return 0;
    if ((io = (struct IORequest *)IExec->AllocSysObjectTags(ASOT_IOREQUEST,
        ASOIOR_Size, sizeof(struct IOStdReq), ASOIOR_ReplyPort, port, TAG_DONE)) != NULL)
    {
        if (IExec->OpenDevice("input.device", 0, io, 0) == 0)
        {
            if ((iinput = (struct InputIFace *)IExec->GetInterface((struct Library *)io->io_Device,
                "main", 1, NULL)) != NULL)
            {
                keys = iinput->PeekQualifier();
                IExec->DropInterface((struct Interface *)iinput);
            }
            IExec->CloseDevice(io);
        }
        IExec->FreeSysObject(ASOT_IOREQUEST, io);
    }
    IExec->FreeSysObject(ASOT_PORT, port);
    return keys;
}

void CGUI :: Paint(int32 mx, int32 my, int32 selected, struct IBox *box)
{
    struct RastPort rp, alpharp, *currp;
    struct BitMap *curbm;
    int radius[4], width, height, left, top, right, bottom, op;
    uint32 color;
    BOOL began;

    /* A click in the view: keys are for it again, not the explorer. */
    if (selected)
        SetExpFocus(FALSE);
    /* A mirror line, held where it sticks out of the icon. */
    if (selected && !m_viewdown)
    {
        m_viewdown = TRUE;
        m_symdrag = SymHit(mx, my);
    }
    else if (m_symdrag && selected)
        SymDrag(mx, my);
    if (!selected)
        m_viewdown = FALSE;
    if (m_symdrag)
    {
        if (!selected)
            m_symdrag = 0;
        return;
    }
    /* The Text tool: a click on the icon opens the Text window, after
       this message (not from within the view's input). */
    if (m_mode == GADID_TEXT)
    {
        if (selected && !m_textdown && !m_proj->IsImage() && mx >= 0 && my >= 0 &&
            mx < box->Width / m_scale * m_scale && my < box->Height / m_scale * m_scale)
        {
            int32 x, y;
            struct MyMessage *mymsg;

            GetOffsets(&m_xoffset, &m_yoffset);
            x = mx / m_scale + m_xoffset;
            y = my / m_scale + m_yoffset;
            if (x >= 0 && y >= 0 && x < (int32)m_proj->GetWidth() && y < (int32)m_proj->GetHeight() &&
                (mymsg = (struct MyMessage *)IExec->AllocMem(sizeof(struct MyMessage), MEMF_SHARED|MEMF_CLEAR)) != NULL)
            {
                mymsg->type = MYMSG_TEXT;
                mymsg->value = (int)((x & 0x7FFF) | (y << 16) |
                    ((HeldKeys() & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? TEXTMSG_SHIFT : 0));
                IExec->PutMsg(m_port, (struct Message *)mymsg);
            }
        }
        m_textdown = selected;
        return;
    }
    /* A picture is read-only, and so is a shared or text layer here:
       only Select works on them. */
    if ((m_proj->IsImage() || LockedCurrentLayer()) && m_mode != GADID_SELECT)
        return;
    if (NewTool())
    {
        PaintNew(mx, my, selected, box);
        return;
    }
    GetOffsets(&m_xoffset, &m_yoffset);
    IGraphics->InitRastPort(&rp);
    rp.BitMap = m_proj->GetBitMap(m_state);
    IGraphics->InitRastPort(&alpharp);
    alpharp.BitMap = m_proj->GetAlphaBitMap(m_state);
    if (m_alphamode == 0)
    {
        currp = &rp;
        color = m_color;
        currp->BitMap = curbm = m_proj->GetBitMap(m_state);
        arearp.BitMap = curbm;
    }
    else
    {
        currp = &alpharp;
        color = m_alpha * 0x00010101;
        currp->BitMap = curbm = m_proj->GetAlphaBitMap(m_state);
        arearp.BitMap = curbm;
    }
    IGraphics->SetRPAttrs(currp, RPTAG_APenColor, color, TAG_DONE);
    IGraphics->SetRPAttrs(&arearp, RPTAG_APenColor, color, TAG_DONE);
    began = m_begin;
    if (mx >= 0 && mx < (box->Width - m_scale) && my >= 0 && my < (box->Height - m_scale))
    {
        mx /= m_scale;
        my /= m_scale;
        mx += m_xoffset;
        my += m_yoffset;
        if (mx >= 0 && my >= 0 && mx < m_proj->GetWidth() && my < m_proj->GetHeight())
        {
            if (m_mode == GADID_PIPETTE && selected)
            {
                if (m_alphamode == 0)
                {
                    /* The colour as it is seen, all layers together. */
                    struct RastPort vrp;
                    IGraphics->InitRastPort(&vrp);
                    vrp.BitMap = m_proj->GetViewBitMap(m_state, mx, my, mx, my);
                    color = IP96->p96ReadPixel(&vrp, mx, my);
                    SetAlphaComponent(color >> 24);
                    SetRedComponent((color >> 16) & 0xFF);
                    SetGreenComponent((color >> 8) & 0xFF);
                    SetBlueComponent(color & 0xFF);
                }
                else
                {
                    color = IP96->p96ReadPixel(&alpharp, mx, my);
                    SetAlphaComponent(color & 0xFF);
                }
                UpdateColor();
                UpdateColorWheel();
                UpdateColorSliders();
            }
            else if (m_mode == GADID_FREEHAND || m_mode == GADID_POINTS)
            {
                if (selected)
                {
                    if (!m_begin)
                    {
                        m_begin = TRUE;
                        m_startx = mx;
                        m_starty = my;
                    }
                    if (m_mode == GADID_FREEHAND)
                    {
                        IGraphics->Move(currp, m_startx, m_starty);
                        IGraphics->Draw(currp, mx, my);
                        RedrawIconPart(min(mx, m_startx), min(my, m_starty), max(mx, m_startx), max(my, m_starty));
                        StoreOperation(OP_FREEHAND, m_startx, m_starty, mx, my, m_color);
                    }
                    else if (m_mode == GADID_POINTS)
                    {
                        IGraphics->WritePixel(currp, mx, my);
                        RedrawIconPart(mx, my, mx, my);
                        StoreOperation(OP_POINTS, mx, my, mx, my, m_color);
                    }
                    m_startx = mx;
                    m_starty = my;
                }
                else
                {
                    //StoreCheckpoint();
                    m_begin = FALSE;
                }
            }
            else if (m_mode == GADID_LINE || m_mode == GADID_RECTANGLE || m_mode == GADID_FILLED_RECTANGLE)
            {
                if (selected)
                {
                    if (!m_begin)
                    {
                        m_begin = TRUE;
                        IGraphics->BltBitMap(curbm, 0, 0, m_tempbm, 0, 0, 256, 256, 0xC0, 0xFF, NULL);
                        m_startx = m_endx = mx;
                        m_starty = m_endy = my;
                    }
                    else
                    {
                        IGraphics->BltBitMap(m_tempbm, min(m_startx, m_endx), min(m_starty, m_endy), curbm, min(m_startx, m_endx), min(m_starty, m_endy), abs(m_startx - m_endx) + 1, abs(m_starty - m_endy) + 1, 0xC0, 0xFF, NULL);
                    }
                    if (m_mode == GADID_LINE)
                    {
                        IGraphics->Move(currp, m_startx, m_starty);
                        IGraphics->Draw(currp, mx, my);
                    }
                    else if (m_mode == GADID_RECTANGLE)
                    {
                        IGraphics->Move(currp, m_startx, m_starty);
                        IGraphics->Draw(currp, mx, m_starty);
                        IGraphics->Draw(currp, mx, my);
                        IGraphics->Draw(currp, m_startx, my);
                        IGraphics->Draw(currp, m_startx, m_starty);
                    }
                    else if (m_mode == GADID_FILLED_RECTANGLE)
                    {
                        IGraphics->RectFill(currp, min(m_startx, mx), min(m_starty, my), max(m_startx, mx), max(m_starty, my));
                    }
                    RedrawIconPart(min(min(m_startx, m_endx), mx), min(min(m_starty, m_endy), my), max(max(m_startx, m_endx), mx), max(max(m_starty, m_endy), my));
                    m_endx = mx;
                    m_endy = my;
                }
                else
                {
                    m_begin = FALSE;
                }
            }
            else if (m_mode == GADID_ELLIPSE)
            {
                if (selected)
                {
                    if (!m_begin)
                    {
                        m_begin = TRUE;
                        IGraphics->BltBitMap(curbm, 0, 0, m_tempbm, 0, 0, 256, 256, 0xC0, 0xFF, NULL);
                        m_startx = m_endx = mx;
                        m_starty = m_endy = my;
                    }
                    radius[0] = abs(mx - m_startx);
                    radius[1] = abs(my - m_starty);
                    radius[2] = abs(m_endx - m_startx);
                    radius[3] = abs(m_endy - m_starty);
                    left = max(0, m_startx - radius[0] - 1);
                    top = max(0, m_starty - radius[1] - 1);
                    right = m_startx + radius[0] + 1;
                    bottom = m_starty + radius[1] + 1;
                    left = max(0, m_startx - max(radius[0], radius[2]) - 1);
                    right = max(right, m_startx + radius[2] + 1);
                    top = max(0, m_starty - max(radius[1], radius[3]) - 1);
                    bottom = max(bottom, m_starty + radius[3] + 1);
                    if (right >= m_proj->GetWidth())
                        right = m_proj->GetWidth() - 1;
                    if (bottom >= m_proj->GetHeight())
                        bottom = m_proj->GetHeight() - 1;
                    IGraphics->BltBitMap(m_tempbm, left, top, curbm, left, top, right - left + 1, bottom - top + 1, 0xC0, 0xFF, NULL);
                    IGraphics->DrawEllipse(currp, m_startx, m_starty, radius[0], radius[1]);
                    RedrawIconPart(left, top, right, bottom);
                    m_endx = mx;
                    m_endy = my;
                }
                else
                {
                    //StoreOperation(op, m_startx, m_starty, m_endx, m_endy, color);
                    //StoreCheckpoint();
                    m_begin = FALSE;
                }
            }
            else if (PolyTool())
            {
                if (!m_begin && selected)
                {
                    StoreTemp();
                    m_begin = TRUE;
                    m_polydone = m_polyshown = FALSE;
                    m_polyclick = FALSE;
                    m_startx = mx;
                    m_starty = my;
                    m_polyx[0] = m_startx;
                    m_polyy[0] = m_starty;
                    m_polycount = 0;
                    if (m_mode == GADID_POLYGON || m_polyshown || m_sym[0] || m_sym[1])
                        PolygonShow(FALSE);
                    else
                    {
                        IGraphics->WritePixel(currp, mx, my);
                        RedrawIconPart(mx, my, mx, my);
                    }
                }
                else if (m_begin)
                {
                    if (selected)
                        m_polyclick = TRUE;
                    else if (m_polyclick)
                    {
                        m_polyclick = FALSE;
                        if (m_startx == mx && m_starty == my)
                        {
                            if (m_polycount > 0)
                            {
                                m_polycount++;
                                if (m_polycount < POLYPOINTS)
                                {
                                    m_polyx[m_polycount] = mx;
                                    m_polyy[m_polycount] = my;
                                }
                                else
                                    m_polycount--;
                                m_begin = FALSE;
                                m_polydone = TRUE;
                            }
                        }
                        else
                        {
                            m_polycount++;
                            m_polyx[m_polycount] = mx;
                            m_polyy[m_polycount] = my;
                            if (m_polycount >= POLYPOINTS - 1)
                            {
                                m_begin = FALSE;
                                m_polydone = TRUE;
                            }
                            if (m_mode == GADID_POLYGON || m_polyshown || m_sym[0] || m_sym[1])
                            {
                                if (!m_polydone)
                                    PolygonShow(FALSE);
                            }
                            else
                            {
                                IGraphics->Move(&arearp, m_polyx[m_polycount - 1], m_polyy[m_polycount - 1]);
                                IGraphics->Draw(&arearp, mx, my);
                                RedrawIconPart(min(m_polyx[m_polycount - 1], mx), min(m_polyy[m_polycount - 1], my), max(m_polyx[m_polycount - 1], mx), max(m_polyy[m_polycount - 1], my));
                            }
                        }
                    }
                }
            }
        }
        else if (!PolyTool())
            m_begin = FALSE;
    }
    else if (!PolyTool())
        m_begin = FALSE;
    if (PolyTool() && m_polydone && (m_mode == GADID_POLYGON || m_antialias || m_hassel || m_polyshown || m_sym[0] || m_sym[1]))
    {
        m_polydone = FALSE;
        m_begin = FALSE;
        PolygonShow(TRUE);
    }
    else if (m_mode == GADID_FILLED_POLYGON && m_polydone)
    {
        CreateFilledPolygon();
        m_polydone = FALSE;
        m_begin = FALSE;
        StorePolygon();
        StoreCheckpoint();
    }
    else if (began && (m_begin == FALSE))
    {
        op = OP_NOOP;
        if (m_mode == GADID_LINE)
            op = OP_LINE;
        else if (m_mode == GADID_RECTANGLE)
            op = OP_RECTANGLE;
        else if (m_mode == GADID_FILLED_RECTANGLE)
            op = OP_FILLED_RECTANGLE;
        else if (m_mode == GADID_ELLIPSE)
            op = OP_ELLIPSE;
        if (op != OP_NOOP)
        {
            StoreOperation(op, m_startx, m_starty, m_endx, m_endy, m_color);
        }
        if (m_mode != GADID_PIPETTE)
            StoreCheckpoint();
        if (m_hassel)
            PostRedraw();
    }
    /* Released: what was left without effects gets them. */
    if (!selected)
        FxFlush();
}

void CGUI :: ClearIcon(int state)
{
    struct RastPort rp;

    CancelStroke();
    IGraphics->InitRastPort(&rp);
    rp.BitMap = m_proj->GetBitMap(state);
    IP96->p96RectFill(&rp, 0, 0, 255, 255, 0);
    rp.BitMap = m_proj->GetAlphaBitMap(state);
    IP96->p96RectFill(&rp, 0, 0, 255, 255, 0);
    StoreOperation(OP_CLEAR, 0, 0, 0, 0, 0);
    StoreCheckpoint();
}


