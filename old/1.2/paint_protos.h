
#ifndef ICONED_PAINT_PROTOS_H
#define ICONED_PAINT_PROTOS_H

void CopyBuffer(struct IconEditor *ie);
void FlushBuffer(struct IconEditor *ie);
void FlushTop(struct IconEditor *ie);
void StoreOperation(struct IconEditor *ie, int mode, int16 mx, int16 my, ULONG color, int brushtype);
void StoreCheckpoint(struct IconEditor *ie);
void Redo(struct IconEditor *ie);
void Undo(struct IconEditor *ie);
void PaintFunc(struct IconEditor *ie, uint32 mx, uint32 my, BOOL selected, struct IBox *box);
void MoveTopLeft(struct IconEditor *ie);
void MoveLeft(struct IconEditor *ie);
void MoveRight(struct IconEditor *ie);
void MoveUp(struct IconEditor *ie);
void MoveDown(struct IconEditor *ie);
void MinimizeSketchboard(struct IconEditor *ie);

#endif
