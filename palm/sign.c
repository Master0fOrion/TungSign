/* ---------- signature pad (form 1100, standard Palm OS controls) ----------
 * The pen is sampled in native coordinates with EvtGetPenNative. Buttons are at the bottom in portrait
 * and in a column on the left in landscape (screen rotated with the system button).
 * Palm -> PC:  A5 5A 'G' w(2) h(2) pen(1) ink(1) n(2) (x(2) y(2))*n   x = -1 ends a stroke
 * PC -> Palm:  A5 5A 'g' len text  - result ('!' first = error)
 *              A5 5A 'Q' len text  - signature request: open the pad, text = document name
 */
#define PenForm    1200
#define SendAlert  1002
#define InfoAlert  1003
#define BtnDone    1101
#define BtnClear   1102
#define BtnUndo    1103
#define BtnPen     1104
#define BtnSend    1105
#define SIG_MAX    6000
#define SIG_END    (-1)
#define SEND_WAIT  (10 * SysTicksPerSecond())

static Int16  *gSig;          /* x,y pairs (native screen); SIG_END ends a stroke */
static UInt16  gSigN;
static char    gSigDoc[32];
static RectangleType gPad;    /* signature field, native */
static char    gUser[dlkUserNameBufSize];
static UInt8   gSendSt;       /* 1 - waiting for the PC (animation running) */
static UInt32  gSendT0, gSendNext;
static Int16   gSendPh;
static RectangleType gBox;    /* sending dialog, native */

static const RGBColorType kInk[2] = {{0, 25, 40, 140}, {0, 10, 10, 15}};
static const RGBColorType kGuide = {0, 150, 158, 170};
static const RGBColorType kBlue = {0, 36, 88, 160}, kWhite = {0, 255, 255, 255}, kBlack = {0, 0, 0, 0};
static const RGBColorType kTrack = {0, 215, 222, 232}, kGreen = {0, 30, 150, 70}, kDark = {0, 20, 40, 90};

static void SigExit(void);

static Int16 PenPx(void) { return gPenW == 0 ? 2 : gPenW == 1 ? 3 : 5; }

static void SigLine(Int16 x0, Int16 y0, Int16 x1, Int16 y1)
{
    Int16 w = PenPx(), o = w / 2, dx, dy;
    for (dy = 0; dy < w; dy++)
        for (dx = 0; dx < w; dx++)
            if (w < 4 || !((dx == 0 || dx == w - 1) && (dy == 0 || dy == w - 1)))
                WinDrawLine(x0 + dx - o, y0 + dy - o, x1 + dx - o, y1 + dy - o);
}

static void SigAdd(Int16 x, Int16 y)
{
    if (!gSig) return;
    if (x != SIG_END && gSigN >= SIG_MAX - 1) return;     /* keep room for the stroke end */
    if (gSigN >= SIG_MAX) return;
    gSig[2 * gSigN] = x;
    gSig[2 * gSigN + 1] = y;
    gSigN++;
}

static Int16 SigBase(void) { return gPad.topLeft.y + gPad.extent.y - 40; }
static Int16 PadR(void) { return gPad.topLeft.x + gPad.extent.x; }

/* layout for the orientation and screen height (slider) */
static void SigLayout(FormType *frm)
{
    static const Coord px[5] = {1, 33, 65, 97, 127}, pw[5] = {29, 29, 29, 23, 31};
    Coord w, h;
    UInt16 i, ids[5] = {BtnDone, BtnClear, BtnUndo, BtnPen, BtnSend};
    RectangleType r;
    ResizeForm(frm);
    WinGetDisplayExtent(&w, &h);
    for (i = 0; i < 5; i++) {
        if (w > h) RctSetRectangle(&r, 1, i < 4 ? 32 + i * 17 : h - 14, 36, 12);   /* column on the left */
        else RctSetRectangle(&r, px[i], h - 14, pw[i], 12);
        FrmSetObjectBounds(frm, FrmGetObjectIndex(frm, ids[i]), &r);
    }
    if (w > h) RctSetRectangle(&gPad, 80, 58, w * 2 - 80, h * 2 - 58 - 4);
    else RctSetRectangle(&gPad, 0, 58, w * 2, (h - 17) * 2 - 58);
}

static void SigDrawHeader(void)
{
    char d[longDateStrLength];
    DateTimeType dt;
    UInt16 old = WinSetCoordinateSystem(kCoordinatesStandard);
    FontID f = FntSetFont(stdFont);
    RectangleType r;
    Coord w, h;
    WinGetDisplayExtent(&w, &h);
    TimSecondsToDateTime(TimGetSeconds(), &dt);
    DateToAscii(dt.month, dt.day, dt.year, (DateFormatType)PrefGetPreference(prefDateFormat), d);
    RctSetRectangle(&r, 0, 14, w, 13);
    WinEraseRectangle(&r, 0);
    WinDrawChars(gUser, StrLen(gUser), 2, 15);
    WinDrawChars(d, StrLen(d), w - 2 - FntCharsWidth(d, StrLen(d)), 15);
    WinDrawGrayLine(0, 27, w - 1, 27);
    if (gSigDoc[0]) {
        Int16 n = StrLen(gSigDoc), wd = FntCharsWidth(gSigDoc, n);
        RctSetRectangle(&r, w - 2 - wd - 2, 0, wd + 4, 12);
        WinEraseRectangle(&r, 0);
        WinDrawChars(gSigDoc, n, w - 2 - wd, 0);
    }
    FntSetFont(f);
    WinSetCoordinateSystem(old);
}

static void SigCross(Int16 base)
{
    Int16 x = gPad.topLeft.x + 8;
    WinDrawLine(x, base - 16, x + 10, base - 6);
    WinDrawLine(x, base - 6, x + 10, base - 16);
}

static void SigHint(Int16 base)
{
    const char *s = "Sign above the line";
    UInt16 old;
    WinSetTextColorRGB(&kGuide, NULL);
    old = WinSetCoordinateSystem(kCoordinatesStandard);
    FntSetFont(stdFont);
    WinDrawChars(s, StrLen(s), (gPad.topLeft.x + gPad.extent.x / 2) / 2 - FntCharsWidth(s, StrLen(s)) / 2, base / 2 + 4);
    WinSetCoordinateSystem(old);
}

static void SigDrawPad(void)
{
    UInt16 old, i;
    Int16 base = SigBase();
    WinPushDrawState();
    old = WinSetCoordinateSystem(kCoordinatesNative);
    WinEraseRectangle(&gPad, 0);
    if (gLine) {
        WinSetForeColorRGB(&kGuide, NULL);
        WinDrawLine(gPad.topLeft.x + 26, base, PadR() - 12, base);
        SigCross(base);
    }
    WinSetClip(&gPad);
    WinSetForeColorRGB(&kInk[gInk], NULL);
    for (i = 0; i < gSigN; i++) {
        Int16 *p = gSig + 2 * i;
        if (p[0] == SIG_END) continue;
        if (i > 0 && p[-2] != SIG_END) SigLine(p[-2], p[-1], p[0], p[1]);
        else SigLine(p[0], p[1], p[0], p[1]);
    }
    WinResetClip();
    WinSetCoordinateSystem(old);
    if (gLine && gSigN == 0) SigHint(base);
    WinPopDrawState();
}

static void SigRedraw(FormType *frm)
{
    SigLayout(frm);
    WinEraseWindow();
    FrmDrawForm(frm);
    SigDrawHeader();
    SigDrawPad();
}

/* ---------- animations ---------- */
static void FillRGB(const RGBColorType *c, Int16 x, Int16 y, Int16 w, Int16 h, Int16 corner)
{
    RectangleType r;
    RctSetRectangle(&r, x, y, w, h);
    WinSetForeColorRGB(c, NULL);
    WinDrawRectangle(&r, corner);
}

/* intro: a pen draws the signature line left to right, then the cross and the hint */
static void SigIntro(void)
{
    Int16 base = SigBase(), x0 = gPad.topLeft.x + 26, x1 = PadR() - 12, k, tip, last = -1;
    UInt16 old;
    if (!gLine || gSigN) return;
    WinPushDrawState();
    old = WinSetCoordinateSystem(kCoordinatesNative);
    WinEraseRectangle(&gPad, 0);
    for (k = 1; k <= 14; k++) {
        tip = x0 + (Int32)(x1 - x0) * k / 14;
        if (last >= 0) {                               /* erase the pen at its previous position */
            RectangleType r;
            RctSetRectangle(&r, last - 2, base - 22, 18, 21);
            WinEraseRectangle(&r, 0);
        }
        WinSetForeColorRGB(&kGuide, NULL);
        WinDrawLine(x0, base, tip, base);
        if (k < 14) {                                  /* pen: a slanted stroke with a tip */
            WinSetForeColorRGB(&kDark, NULL);
            WinDrawLine(tip, base - 2, tip + 12, base - 20);
            WinDrawLine(tip + 1, base - 2, tip + 13, base - 20);
            WinDrawLine(tip + 2, base - 2, tip + 14, base - 20);
            last = tip;
        }
        SysTaskDelay(2);
    }
    WinSetForeColorRGB(&kGuide, NULL);
    SigCross(base);
    WinSetCoordinateSystem(old);
    SigHint(base);
    WinPopDrawState();
}

/* confirm: a selection frame grows from the signature's center to its bounds */
static void SigSelectAnim(void)
{
    Int16 x0 = 32767, y0 = 32767, x1 = -1, y1 = -1, i, k, cx, cy;
    UInt16 old;
    RectangleType r;
    for (i = 0; i < gSigN; i++) {
        Int16 x = gSig[2 * i], y = gSig[2 * i + 1];
        if (x == SIG_END) continue;
        if (x < x0) x0 = x; if (x > x1) x1 = x;
        if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
    if (x1 < 0) return;
    x0 -= 8; y0 -= 8; x1 += 8; y1 += 8;
    if (x0 < gPad.topLeft.x + 2) x0 = gPad.topLeft.x + 2;
    if (y0 < gPad.topLeft.y + 2) y0 = gPad.topLeft.y + 2;
    if (x1 > PadR() - 3) x1 = PadR() - 3;
    cx = (x0 + x1) / 2; cy = (y0 + y1) / 2;
    WinPushDrawState();
    old = WinSetCoordinateSystem(kCoordinatesNative);
    for (k = 1; k <= 6; k++) {
        RctSetRectangle(&r, cx - (cx - x0) * k / 6, cy - (cy - y0) * k / 6, (x1 - x0) * k / 6 + 1, (y1 - y0) * k / 6 + 1);
        WinInvertRectangleFrame(simpleFrame, &r);
        SysTaskDelay(3);
        WinInvertRectangleFrame(simpleFrame, &r);
    }
    RctSetRectangle(&r, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    WinSetForeColorRGB(&kBlue, NULL);
    WinDrawRectangleFrame(simpleFrame, &r);
    RctInsetRectangle(&r, 1);
    WinDrawRectangleFrame(simpleFrame, &r);
    WinSetCoordinateSystem(old);
    WinPopDrawState();
}

/* Palm OS 5-style dialog: blue title bar, white body */
static void BoxText(const char *s, Int16 yOff, FontID font)
{
    UInt16 old = WinSetCoordinateSystem(kCoordinatesStandard);
    RectangleType r;
    Int16 bx = gBox.topLeft.x / 2, bw = gBox.extent.x / 2, n = StrLen(s);
    FntSetFont(font);
    RctSetRectangle(&r, bx + 2, (gBox.topLeft.y + yOff) / 2, bw - 4, FntLineHeight());
    WinSetBackColorRGB(&kWhite, NULL);
    WinEraseRectangle(&r, 0);
    WinSetTextColorRGB(&kBlack, NULL);
    while (n > 0 && FntCharsWidth(s, n) > bw - 8) n--;
    WinDrawChars(s, n, bx + bw / 2 - FntCharsWidth(s, n) / 2, (gBox.topLeft.y + yOff) / 2);
    WinSetCoordinateSystem(old);
}

static void BoxOpen(const char *title)
{
    Int16 w = gPad.extent.x - 40, h = 136;
    UInt16 old;
    if (w > 300) w = 300;
    RctSetRectangle(&gBox, gPad.topLeft.x + (gPad.extent.x - w) / 2, gPad.topLeft.y + (gPad.extent.y - h) / 2, w, h);
    WinPushDrawState();
    old = WinSetCoordinateSystem(kCoordinatesNative);
    FillRGB(&kGuide, gBox.topLeft.x + 3, gBox.topLeft.y + 3, w, h, 6);              /* shadow */
    FillRGB(&kBlue, gBox.topLeft.x, gBox.topLeft.y, w, h, 6);
    FillRGB(&kWhite, gBox.topLeft.x + 2, gBox.topLeft.y + 26, w - 4, h - 28, 0);
    WinSetCoordinateSystem(kCoordinatesStandard);
    FntSetFont(boldFont);
    WinSetTextColorRGB(&kWhite, NULL);
    WinSetBackColorRGB(&kBlue, NULL);
    WinDrawChars(title, StrLen(title), gBox.topLeft.x / 2 + 4, gBox.topLeft.y / 2 + 1);
    WinSetCoordinateSystem(old);
    WinPopDrawState();
}

/* bar: frac 0..100; ph >= 0 = bouncing block (waiting for the answer) */
static void BoxBar(Int16 frac, Int16 ph)
{
    Int16 x = gBox.topLeft.x + 20, y = gBox.topLeft.y + 82, w = gBox.extent.x - 40;
    UInt16 old;
    WinPushDrawState();
    old = WinSetCoordinateSystem(kCoordinatesNative);
    FillRGB(&kDark, x - 2, y - 2, w + 4, 18, 4);
    FillRGB(&kTrack, x, y, w, 14, 3);
    if (ph < 0) { if (frac > 0) FillRGB(&kBlue, x, y, (Int32)w * frac / 100, 14, 3); }
    else {
        Int16 bw = w / 4, span = w - bw, p = ph % 20, off = (Int32)span * (p < 10 ? p : 20 - p) / 10;
        FillRGB(&kBlue, x + off, y, bw, 14, 3);
    }
    WinSetCoordinateSystem(old);
    WinPopDrawState();
}

/* success: a check mark is drawn stroke by stroke, then its caption */
static void BoxCheck(const char *line1, const char *line2)
{
    Int16 cx = gBox.topLeft.x + gBox.extent.x / 2, cy = gBox.topLeft.y + 58, k, t;
    Int16 ax = cx - 22, ay = cy, bx = cx - 8, by = cy + 14, ex = cx + 22, ey = cy - 16;
    UInt16 old;
    WinPushDrawState();
    old = WinSetCoordinateSystem(kCoordinatesNative);
    FillRGB(&kWhite, gBox.topLeft.x + 2, gBox.topLeft.y + 26, gBox.extent.x - 4, gBox.extent.y - 28, 0);
    WinSetForeColorRGB(&kGreen, NULL);
    for (k = 1; k <= 10; k++) {
        Int16 x, y;
        if (k <= 4) { x = ax + (bx - ax) * k / 4; y = ay + (by - ay) * k / 4; }
        else { x = bx + (ex - bx) * (k - 4) / 6; y = by + (ey - by) * (k - 4) / 6; }
        for (t = -2; t <= 2; t++) {
            if (k <= 4) WinDrawLine(ax, ay + t, x, y + t);
            else { WinDrawLine(ax, ay + t, bx, by + t); WinDrawLine(bx, by + t, x, y + t); }
        }
        SysTaskDelay(2);
    }
    WinSetCoordinateSystem(old);
    WinPopDrawState();
    BoxText(line1, 84, boldFont);
    if (line2) BoxText(line2, 104, stdFont);
}

/* stroke: poll the pen while it is down */
static void SigCapture(void)
{
    WinHandle win = FrmGetWindowHandle(FrmGetActiveForm());
    Int16 x, y, lx, ly, x0 = gPad.topLeft.x, y0 = gPad.topLeft.y;
    Int16 x1 = x0 + gPad.extent.x - 1, y1 = y0 + gPad.extent.y - 1;
    Boolean down;
    UInt16 old;
    WinPushDrawState();
    old = WinSetCoordinateSystem(kCoordinatesNative);
    WinSetForeColorRGB(&kInk[gInk], NULL);
    WinSetClip(&gPad);
    EvtGetPenNative(win, &lx, &ly, &down);
    SigAdd(lx, ly);
    SigLine(lx, ly, lx, ly);
    while (down) {
        EvtGetPenNative(win, &x, &y, &down);
        if (!down) break;
        if (x < x0) x = x0; else if (x > x1) x = x1;
        if (y < y0) y = y0; else if (y > y1) y = y1;
        if (x == lx && y == ly) continue;
        SigAdd(x, y);
        SigLine(lx, ly, x, y);
        lx = x; ly = y;
    }
    SigAdd(SIG_END, SIG_END);
    WinResetClip();
    WinSetCoordinateSystem(old);
    WinPopDrawState();
    EvtFlushPenQueue();
}

static void SigUndo(void)
{
    UInt16 n;
    if (!gSigN || gSendSt) return;
    n = gSigN - 1;                                   /* the last SIG_END */
    while (n > 0 && gSig[2 * (n - 1)] != SIG_END) n--;
    gSigN = n;
    SigDrawPad();
}

static void SigClear(void)
{
    gSigN = 0;
    SigDrawPad();
}

static void SigSend(void)
{
    UInt8 h[11];
    Int16 *buf;
    UInt16 i, ox = gPad.topLeft.x, oy = gPad.topLeft.y, part, sent = 0;
    if (gSendSt) return;
    if (!gSigN) { FrmCustomAlert(InfoAlert, "Nothing to send yet: sign above the line.", "", ""); return; }
    if (!gOpen) { FrmCustomAlert(InfoAlert, "Not connected to the PC.", "", ""); return; }
    SigSelectAnim();
    if (FrmAlert(SendAlert) != 0) { SigDrawPad(); return; }
    SigDrawPad();
    buf = MemPtrNew(gSigN * 4);
    if (!buf) return;
    for (i = 0; i < gSigN * 2; i += 2) {             /* 68k is big-endian, like the protocol */
        buf[i] = gSig[i] == SIG_END ? SIG_END : gSig[i] - ox;
        buf[i + 1] = gSig[i] == SIG_END ? SIG_END : gSig[i + 1] - oy;
    }
    BoxOpen("Sending Signature");
    BoxText("Sending to the PC...", 40, stdFont);
    BoxBar(0, -1);
    h[0] = 0xA5; h[1] = 0x5A; h[2] = 'G';
    h[3] = gPad.extent.x >> 8; h[4] = gPad.extent.x & 0xFF;
    h[5] = gPad.extent.y >> 8; h[6] = gPad.extent.y & 0xFF;
    h[7] = gPenW; h[8] = gInk;
    h[9] = gSigN >> 8; h[10] = gSigN & 0xFF;
    Send(h, 11);
    part = (gSigN * 4 + 7) / 8;                      /* 8 parts: the bar fills */
    for (i = 0; i < 8 && sent < gSigN * 4; i++) {
        UInt16 n = gSigN * 4 - sent < part ? gSigN * 4 - sent : part;
        Send((UInt8 *)buf + sent, n);
        sent += n;
        BoxBar((Int32)sent * 100 / (gSigN * 4), -1);
        SysTaskDelay(3);
    }
    MemPtrFree(buf);
    BoxText("Waiting for the PC...", 40, stdFont);
    gSendSt = 1;
    gSendPh = 0;
    gSendT0 = TimGetTicks();
    gSendNext = 0;
}

/* from the event loop: waiting animation and timeout */
static void SigTick(void)
{
    if (!gSendSt || TimGetTicks() < gSendNext) return;
    gSendNext = TimGetTicks() + 6;
    BoxBar(0, gSendPh++);
    if (TimGetTicks() - gSendT0 > SEND_WAIT) {
        gSendSt = 0;
        SigRedraw(FrmGetActiveForm());
        FrmCustomAlert(InfoAlert, "No answer from the PC. Is the PC program running?", "", "");
    }
}

static void SigPenDialog(void)
{
    FormType *prev = FrmGetActiveForm(), *f = FrmInitForm(PenForm);
    UInt16 r;
    FrmSetControlGroupSelection(f, 1, 1201 + gPenW);
    FrmSetControlGroupSelection(f, 2, 1204 + gInk);
    FrmSetControlGroupSelection(f, 3, gLine ? 1206 : 1207);
    r = FrmDoDialog(f);
    if (r == 1208) {
        gPenW = FrmGetObjectId(f, FrmGetControlGroupSelection(f, 1)) - 1201;
        gInk = FrmGetObjectId(f, FrmGetControlGroupSelection(f, 2)) - 1204;
        gLine = FrmGetObjectId(f, FrmGetControlGroupSelection(f, 3)) == 1206;
        if (gPenW > 2) gPenW = 1;
        if (gInk > 1) gInk = 0;
    }
    FrmDeleteForm(f);
    FrmSetActiveForm(prev);
    if (r == 1208) SigDrawPad();
}

/* packet 'g' (PC answer) or 'Q' (signature request) */
static void SigRecvText(Boolean request)
{
    char t[80], *nl;
    Int16 n = GetB(PKT_TIMEOUT), i, c;
    if (n < 0) return;
    for (i = 0; i < n; i++) {
        if ((c = GetB(PKT_TIMEOUT)) < 0) return;
        if (i < (Int16)sizeof(t) - 1) t[i] = (char)c;
    }
    t[n < (Int16)sizeof(t) - 1 ? n : (Int16)sizeof(t) - 1] = 0;
    if (request) {
        StrNCopy(gSigDoc, t, sizeof(gSigDoc) - 1);
        gSigDoc[sizeof(gSigDoc) - 1] = 0;
        if (gSigning) SigDrawHeader();
        else FrmGotoForm(SignForm);
        return;
    }
    if (!gSigning) return;
    gSendSt = 0;
    if (t[0] == '!') {                               /* error: keep the signature */
        SigRedraw(FrmGetActiveForm());
        FrmCustomAlert(InfoAlert, t + 1, "", "");
        return;
    }
    nl = StrChr(t, '\n');
    if (nl) *nl = 0;
    nl = StrChr(t, ':');                             /* "Saved on PC: sign_....png" -> file name */
    BoxCheck("Saved on the PC", nl ? nl + 2 : t);
    SysTaskDelay(SysTicksPerSecond() * 3 / 2);
    gSigN = 0;
    gSigDoc[0] = 0;
    SigRedraw(FrmGetActiveForm());                   /* TungSign: ready for the next signature */
    SigIntro();
}

/* leaving the signature form: TungSign closes (back to the Launcher) */
static void SigExit(void)
{
    EventType e;
    MemSet(&e, sizeof(e), 0);
    e.eType = appStopEvent;
    EvtAddEventToQueue(&e);
}

static Boolean SignHandler(EventType *e)
{
    FormType *frm = FrmGetActiveForm();
    switch (e->eType) {
    case frmOpenEvent:
        gSigning = true;
        if (!gSig) gSig = MemPtrNew(SIG_MAX * 4);
        gUser[0] = 0;
        DlkGetSyncInfo(NULL, NULL, NULL, gUser, NULL, NULL);
        SetupDIA(frm);
        SigRedraw(frm);
        SigIntro();
        return true;
    case frmUpdateEvent:
    case winDisplayChangedEvent:
        CheckDisplay();
        SigRedraw(frm);
        if (gSendSt) gSendSt = 0;                    /* rotated while waiting - the dialog is gone */
        return true;
    case frmCloseEvent:
        gSigning = false;
        return false;
    case penDownEvent:
        if (gSendSt) return true;
        if (gSig && RctPtInRectangle(e->screenX * 2, e->screenY * 2, &gPad)) {
            SigCapture();
            return true;
        }
        return false;
    case ctlSelectEvent:
        if (gSendSt) return true;
        switch (e->data.ctlSelect.controlID) {
        case BtnDone:  SigExit(); break;
        case BtnClear: SigClear(); break;
        case BtnUndo:  SigUndo(); break;
        case BtnPen:   SigPenDialog(); break;
        case BtnSend:  SigSend(); break;
        }
        return true;
    default:
        return false;
    }
}
