#pragma once
#define HOLD_SLOTS 10
#define HOLD_SLOP  8
#define HOLD_LOG   16

typedef struct { unsigned char Down, Moving; int Ax, Ay, Wander; unsigned Frames, MaxGap; unsigned long long T0, Last; } HOLD_SLOT;

typedef struct { unsigned short Ms, Frames, Wander, MaxGap, SinceUp, Moved; } HOLD_REC;
typedef struct { HOLD_SLOT Slot[HOLD_SLOTS]; HOLD_REC Rec[HOLD_LOG]; unsigned Count; unsigned long long LastUp; unsigned short SinceUp[HOLD_SLOTS]; } HOLD_STATE;

static __inline unsigned short HoldCap(unsigned long long v) { return v > 0xFFFF ? 0xFFFF : (unsigned short)v; }

static __inline int HoldUpdate(HOLD_STATE* S, unsigned long long Now, const unsigned char* Down, int* X, int* Y)
{
    int i, ended = 0;
    for (i = 0; i < HOLD_SLOTS; i++) {
        HOLD_SLOT* s = &S->Slot[i];
        if (Down[i]) {
            int dx, dy, w;
            if (!s->Down) {
                s->Down = 1; s->Moving = 0; s->Ax = X[i]; s->Ay = Y[i]; s->Wander = 0; s->Frames = 0; s->MaxGap = 0;
                s->T0 = Now; s->Last = Now; S->SinceUp[i] = S->LastUp ? HoldCap(Now - S->LastUp) : 0xFFFF;
            }
            dx = X[i] - s->Ax; dy = Y[i] - s->Ay;
            w = dx < 0 ? -dx : dx; if ((dy < 0 ? -dy : dy) > w) w = dy < 0 ? -dy : dy;
            if (w > s->Wander) s->Wander = w;
            if (Now - s->Last > s->MaxGap) s->MaxGap = (unsigned)(Now - s->Last);
            s->Last = Now; s->Frames++;
            if (!s->Moving && dx * dx + dy * dy > HOLD_SLOP * HOLD_SLOP) s->Moving = 1;
            if (!s->Moving) { X[i] = s->Ax; Y[i] = s->Ay; }
        } else if (s->Down) {
            HOLD_REC* r = &S->Rec[S->Count++ % HOLD_LOG];
            r->Ms = HoldCap(Now - s->T0); r->Frames = HoldCap(s->Frames); r->Wander = HoldCap((unsigned)s->Wander);
            r->MaxGap = HoldCap(s->MaxGap); r->SinceUp = S->SinceUp[i]; r->Moved = s->Moving;
            s->Down = 0; S->LastUp = Now; ended = 1;
        }
    }
    return ended;
}
