// wwe2k14 Android port (Session 71, ANDROID_PLAN F1): the touch controls' layout, drawing and touch logic. Plain Java
// with no Android types, so tools/android/touch_preview draws it and drives it with made-up touches on the PC; the
// Android side (TouchOverlay) only hands it a Painter and the touches.
//
// Layout (Jarrod's reference picture, 2026-10-28): left - LT in the top corner, LB inside it, the left stick upper
// left, the d-pad below and inward of it, L3 in the bottom corner; right - RT in the top corner, RB inside it, A B X Y
// (coloured rings: Y yellow, X blue, B red, A green), the right stick below and inward, R3 in the bottom corner; View
// and Start at the top centre ("Top centre is smart") (the picture's curved background bands left out at Jarrod's word). Positions are in
// units of the screen's height, measured from the nearer side edge, so the clusters stay at the edges on any width.
//
// Session 72 part 8 (a playtester's unfolded Honor Magic V6, about 1.1:1: the two sides met in the middle, the d-pad
// on the right stick): each side reaches 0.735 units in from its edge, so the layout needs a screen at least
// kMinAspect times as wide as tall. On a squarer screen the unit is the width / kMinAspect instead of the height; the
// top row (triggers, bumpers, View / Start) keeps its place from the top, everything else from the bottom (the thumbs'
// corners). Phones (2:1 and wider) are unchanged.
//
// Session 74 (players asked to move the controls): an edit mode where a finger drags a control to a new place, with
// the editor's buttons on the screen. Each control keeps an offset from its default place in units, so a layout made
// on one screen lands the same way on another; a control never leaves the screen. Size still shrinks to what fits the
// default layout, and the offsets come on top. Saved as text (layoutText).
//
// S114 PADSIZE (players asked for individually resizeable controls): each control keeps its own size k, which
// multiplies the overall Size after the fit, so the touch area (hit) follows the drawn size. Saved as "SIZE NAME k"
// lines.
//
// S141 (button style): the buttons can look PlayStation instead of Xbox - shapes (cross, circle, square, triangle)
// and L1 / L2 / R1 / R2 in place of the Xbox letters, the way PES does it (one layout, only the look changes). The
// style is draw-only: the controls keep their Xbox names in touch_layout.txt, and the game buttons stay the same.
//
// S146 (the button editor, after the PES editor the player showed us): tapping a control selects it (a green ring)
// and a panel for that control opens along the bottom - its name, a size slider, an opacity slider, and Shown /
// Sticky / Snap switches; the panel moves to the top while a control low on the screen is selected, so it never
// covers the control being edited. RESET THIS / RESET ALL / CANCEL / DONE sit at the top right. Two fingers on one
// control pinch it bigger or smaller. Every control also moves and sizes on its own now, the face buttons included
// (they used to move as one; a layout saved then still loads to the same places, as it named all four). Per control
// the layout file can now also carry "ALPHA NAME v" (its own opacity; no line = the launcher's Opacity), "HIDE NAME
// 1" (not drawn and not touched in a game, drawn faded here so it can be turned back on), "STICKY NAME 1" (tap to
// hold, tap again to let go) and "SNAP NAME 1" (its centre snaps to a grid while it is dragged). The keyword lines
// are three fields whose first is no control's name, so an older build reads the file and skips them, as with SIZE.
package com.unknuw.wwe2k14.unofficial;

public final class TouchPad {

    /** What TouchPad draws with (Android Canvas on the phone, Java2D in the preview). Colours are ARGB. */
    public interface Painter {
        void circle(float cx, float cy, float r, int argb, boolean fill, float stroke);
        void roundRect(float l, float t, float r, float b, float radius, int argb, boolean fill, float stroke);
        void line(float x0, float y0, float x1, float y1, int argb, float stroke);
        void text(String s, float cx, float cy, float size, int argb);
        /** How wide text draws at this size, so the editor's panel can left-align its labels. */
        float textWidth(String s, float size);
    }

    // SDL_GamepadButton numbers (src/android_touch.h): the bit of each button in buttons().
    public static final int A = 0, B = 1, X = 2, Y = 3, BACK = 4, START = 6, L3 = 7, R3 = 8, LB = 9, RB = 10,
            UP = 11, DOWN = 12, LEFT = 13, RIGHT = 14;
    // Controls that are not buttons in SDL's sense.
    public static final int LT = 100, RT = 101, LSTICK = 102, RSTICK = 103, DPAD = 104;
    static final float kMinAspect = 1.65f;

    private static final int GREEN = 0xFF6CC24A, RED = 0xFFE5533D, BLUE = 0xFF3B8EDE, YELLOW = 0xFFE8C23A;

    // S141 (button style): PlayStation's button colours (PES's TouchOverlayView): the cross blue, the circle red, the
    // square pink, the triangle green; the triggers blue (L2) and rose (R2). The bumpers' grey is PES's fill colour,
    // not a text colour, so L1 / R1 keep the white label.
    private static final int PS_CROSS = 0xFF3B5BA9, PS_CIRCLE = 0xFFB4232F, PS_SQUARE = 0xFF9D3F8C,
            PS_TRIANGLE = 0xFF1E8C6B, PS_LT = 0xFF0EA5E9, PS_RT = 0xFFE11D48;

    /** The button style: Xbox letters, or PlayStation shapes. Out of range reads as Xbox. */
    public static final int BUTTON_STYLE_XBOX = 0, BUTTON_STYLE_PLAYSTATION = 1;
    private int buttonStyle = BUTTON_STYLE_XBOX;

    /** The button style drawn (the layout and the game buttons are the same either way). */
    public int buttonStyle() { return buttonStyle; }
    public void setButtonStyle(int style) {
        buttonStyle = style == BUTTON_STYLE_PLAYSTATION ? BUTTON_STYLE_PLAYSTATION : BUTTON_STYLE_XBOX;
    }

    /** The label drawn for a control: the PlayStation name in PlayStation style, else its Xbox label. The face
     * buttons draw shapes instead of text in PlayStation style (drawPsSymbol), so they are not listed here. */
    private String displayLabel(Control c) {
        if (buttonStyle != BUTTON_STYLE_PLAYSTATION) return c.label;
        switch (c.id) {
            case LT: return "L2";
            case LB: return "L1";
            case RT: return "R2";
            case RB: return "R1";
            default: return c.label;
        }
    }
    /** A face button's colour: its PlayStation colour in PlayStation style, else its Xbox colour. */
    private int faceColor(Control c) {
        if (buttonStyle != BUTTON_STYLE_PLAYSTATION) return c.color;
        switch (c.id) {
            case A: return PS_CROSS;
            case B: return PS_CIRCLE;
            case X: return PS_SQUARE;
            default: return PS_TRIANGLE;  // Y
        }
    }
    /** A pill's label colour: the trigger's PlayStation colour in PlayStation style, else the white line colour. */
    private int pillTextColor(Control c, int line) {
        if (buttonStyle != BUTTON_STYLE_PLAYSTATION) return line;
        if (c.id == LT) return a(PS_LT, 1);
        if (c.id == RT) return a(PS_RT, 1);
        return line;
    }

    /** One control: where it is (pixels, set by layout()) and how it looks. */
    private static final class Control {
        final int id;
        final String label;
        final int color;
        float cx, cy, r;   // centre; r = radius (round controls) or half height (pills)
        float hw;          // pills: half width (0 = round)
        float offX, offY;  // Session 74: moved this far from the default place (units)
        float k = 1f;      // S114 PADSIZE: this control's own size, times the overall Size
        float alpha = -1f; // S146: this control's own opacity (0.05..1); -1 = the launcher's Opacity
        boolean shown = true;   // S146: drawn and touched in a game (the editor draws it faded either way)
        boolean sticky;         // S146: tap to hold, tap again to let go (buttons and triggers)
        boolean snap;           // S146: the centre snaps to a grid while it is dragged in the editor
        boolean latched;        // S146: held by a sticky tap right now (never saved)
        Control(int id, String label, int color) { this.id = id; this.label = label; this.color = color; }
        float halfWidth() { return hw > 0 ? hw : r; }
        String name() { return !label.isEmpty() ? label : id == LSTICK ? "LSTICK" : id == RSTICK ? "RSTICK" : "DPAD"; }
        boolean hit(float x, float y, float slack) {
            if (hw > 0) return Math.abs(x - cx) <= hw * slack && Math.abs(y - cy) <= r * slack;
            float dx = x - cx, dy = y - cy, rr = r * slack;
            return dx * dx + dy * dy <= rr * rr;
        }
    }

    private final Control[] controls = {
        new Control(LT, "LT", 0), new Control(LB, "LB", 0), new Control(RT, "RT", 0), new Control(RB, "RB", 0),
        new Control(LSTICK, "", 0), new Control(RSTICK, "", 0), new Control(DPAD, "", 0),
        new Control(A, "A", GREEN), new Control(B, "B", RED), new Control(X, "X", BLUE), new Control(Y, "Y", YELLOW),
        new Control(L3, "L3", 0), new Control(R3, "R3", 0), new Control(BACK, "VIEW", 0), new Control(START, "START", 0),
    };

    private float width, height, unit, scale = 1f, globalAlpha = 0.7f, curAlpha = 0.7f;

    // Pad state.
    private int buttons;
    private float lx, ly, rx, ry, lt, rt;
    // Each finger (pointer id -> the control it went down on; 16 at most).
    private final int[] pointerControl = new int[16];
    private final float[] pointerX = new float[16], pointerY = new float[16];

    public TouchPad() {
        java.util.Arrays.fill(pointerControl, -1);
    }

    /** size: percent (60..150, the launcher's Size); opacity: percent (20..100). */
    public void layout(float w, float h, int sizePercent, int opacityPercent) {
        width = w;
        height = h;
        unit = Math.min(h, w / kMinAspect);
        globalAlpha = Math.max(0.2f, Math.min(1f, opacityPercent / 100f));
        // Part 8: the chosen Size, or the largest below it that fits (at 150% the face buttons ran into the right stick
        // and RB and B went off the edge, on phones too): 5% steps down until no two controls overlap.
        for (scale = Math.max(0.6f, Math.min(1.5f, sizePercent / 100f)); ; scale -= 0.05f) {
            placeDefaults();
            if (scale <= 0.6f || fits()) break;
        }
        applySizes();  // S114 PADSIZE: after the fit (a control's own size never shrinks the others)
        applyOffsets();
    }

    private void place() {
        placeDefaults();
        applySizes();
        applyOffsets();
    }

    private void placeDefaults() {
        float w = width, H = unit, s = scale;
        for (Control c : controls) {
            switch (c.id) {
                case LT: pill(c, left(0.12f), 0.20f, 0.075f * s, 0.045f * s); break;
                case LB: pill(c, left(0.40f), 0.20f, 0.075f * s, 0.045f * s); break;
                case RT: pill(c, right(0.12f), 0.20f, 0.075f * s, 0.045f * s); break;
                case RB: pill(c, right(0.40f), 0.20f, 0.075f * s, 0.045f * s); break;
                case LSTICK: round(c, left(0.27f), 0.47f, 0.135f * s); break;
                case RSTICK: round(c, right(0.60f), 0.74f, 0.135f * s); break;
                case DPAD: round(c, left(0.60f), 0.74f, 0.13f * s); break;
                case Y: round(c, right(0.27f), 0.47f - 0.125f * s, 0.058f * s); break;
                case X: round(c, right(0.27f) - 0.125f * s * H, 0.47f, 0.058f * s); break;
                case B: round(c, right(0.27f) + 0.125f * s * H, 0.47f, 0.058f * s); break;
                case A: round(c, right(0.27f), 0.47f + 0.125f * s, 0.058f * s); break;
                case L3: round(c, left(0.13f), 0.86f, 0.05f * s); break;
                case R3: round(c, right(0.13f), 0.86f, 0.05f * s); break;
                case BACK: pill(c, w / 2 - 0.13f * H, 0.08f, 0.075f * s, 0.035f * s); break;
                case START: pill(c, w / 2 + 0.13f * H, 0.08f, 0.075f * s, 0.035f * s); break;
                default: break;
            }
        }
    }
    /** Every control on the screen and none overlapping another (boxes: a round control's square). Hidden controls
     * count too (S146): hiding one must not make the rest grow. */
    private boolean fits() {
        java.util.List<Object[]> b = boxes();
        for (int i = 0; i < b.size(); i++) {
            float[] p = (float[]) b.get(i)[1];
            if (p[0] < 0 || p[1] < 0 || p[2] > width || p[3] > height) return false;
            for (int j = i + 1; j < b.size(); j++) {
                float[] q = (float[]) b.get(j)[1];
                if (p[0] < q[2] && q[0] < p[2] && p[1] < q[3] && q[1] < p[3]) return false;
            }
        }
        return true;
    }
    /** The Size in use after layout (percent): the chosen one, or the largest below it that fits. */
    public int sizeUsed() { return Math.round(scale * 100); }
    private float left(float u) { return u * unit; }
    private float right(float u) { return width - u * unit; }
    // A height in units: the top row (yu <= 0.25) from the top edge, the rest from the bottom (the same on a phone,
    // where the unit is the height).
    private float y(float yu) { return yu <= 0.25f || unit == height ? yu * unit : height - (1 - yu) * unit; }
    private void round(Control c, float x, float yu, float ru) { c.cx = x; c.cy = y(yu); c.r = ru * unit; c.hw = 0; }
    private void pill(Control c, float x, float yu, float hwu, float hhu) { c.cx = x; c.cy = y(yu); c.hw = hwu * unit; c.r = hhu * unit; }
    private Control find(int id) { for (Control c : controls) if (c.id == id) return c; return null; }
    /** A control's centre in pixels (after layout), for the PC preview's checks; null for an unknown id. */
    public float[] centre(int id) { Control c = find(id); return c == null ? null : new float[] {c.cx, c.cy}; }
    /** The layout's unit in pixels: the height, or the width / kMinAspect on a squarer screen. */
    public float unit() { return unit; }
    /** Every control's box (left, top, right, bottom) in pixels with its label ("" for sticks / d-pad), for the checks. */
    public java.util.List<Object[]> boxes() { return boxes(true); }
    /** The shown controls' boxes (S146): where the corner icon and the gear may not sit. */
    public java.util.List<Object[]> shownBoxes() { return boxes(false); }
    private java.util.List<Object[]> boxes(boolean all) {
        java.util.List<Object[]> out = new java.util.ArrayList<>();
        for (Control c : controls) {
            if (!all && !c.shown) continue;
            float hx = c.halfWidth();
            out.add(new Object[] {c.name(), new float[] {c.cx - hx, c.cy - c.r, c.cx + hx, c.cy + c.r}});
        }
        return out;
    }

    // ------------------------------------------------------------------ the editor (Session 74, S146)

    /** What a tap on one of the editor's top-right buttons did (editUp). The resets have already happened. */
    public static final int EDIT_NONE = 0, EDIT_DONE = 1, EDIT_RESET_ALL = 2, EDIT_CANCEL = 3, EDIT_RESET_THIS = 4;
    private static final String[] kActionLabels = {"", "DONE", "RESET ALL", "CANCEL", "RESET THIS"};
    private static final String[] kActionLabelsId = {"", "SELESAI", "ATUR ULANG SEMUA", "BATAL", "ATUR ULANG YANG INI"};
    // The action row's order on the screen, left to right (PES's order, with CANCEL kept before DONE).
    private static final int[] kActionOrder = {EDIT_RESET_THIS, EDIT_RESET_ALL, EDIT_CANCEL, EDIT_DONE};
    private static final float[] kActionWidths = {0, 0.15f, 0.30f, 0.13f, 0.34f};  // by EDIT_* (units)
    /** The panel's switches, for toggleBox. */
    public static final int TOGGLE_SHOWN = 0, TOGGLE_STICKY = 1, TOGGLE_SNAP = 2;
    // What a finger in the editor is holding on the panel.
    private static final int PANEL_NONE = 0, PANEL_SIZE = 1, PANEL_OPACITY = 2;
    private static final float kPanelH = 0.245f, kIdleH = 0.068f, kSnapGrid = 0.05f;

    private boolean editing;
    private boolean indonesian;  // the player's language (TouchOverlay sets it): the editor's words follow it
    private float[] editStart;   // every control's editor state when editing began (CANCEL puts it back)
    private int selected = -1;   // the control the panel edits (an index), or -1
    private boolean panelAtTop;  // the panel sits at the top while a low control is selected (decided on select / drop)
    // Each finger in the editor: the action button it went down on, the control it drags (pointerControl), a control
    // under an action button it may yet drag (pointerPending), the panel slider it holds, and where it is now.
    private final int[] pointerEdit = new int[16], pointerPending = new int[16], pointerPanel = new int[16];
    private final float[] editX = new float[16], editY = new float[16];
    private final float[] dragX0 = new float[16], dragY0 = new float[16], dragOffX0 = new float[16], dragOffY0 = new float[16];
    // The size slider's and the pinch's offsets when the gesture began: each step lays out from them, so a control
    // held on the screen while it is big goes back to its place when it shrinks in the same gesture (S114 review).
    private float[] grabOff;
    private int panelIndex = -1;  // the control a panel slider grabbed (another finger may select another meanwhile)
    // A pinch: the control (an index), its two fingers, their spread and the control's size when it began.
    private int pinchIndex = -1, pinchPtrA = -1, pinchPtrB = -1;
    private float pinchSpread0, pinchK0;

    /** The player's language for the editor's words (English until set). */
    public void setIndonesian(boolean indonesian) { this.indonesian = indonesian; }
    private String t(String en, String id) { return indonesian ? id : en; }
    /** Buttons and triggers can be sticky; the sticks and the d-pad cannot. */
    private static boolean buttonLike(int id) { return id != LSTICK && id != RSTICK && id != DPAD; }

    // Each control's offset on its own (S146: the face buttons too), held wholly on the screen; the offset it ended
    // up with is kept.
    private void applyOffsets() {
        for (Control c : controls) {
            float hx = c.halfWidth();
            float dx = Math.max(-(c.cx - hx), Math.min(width - (c.cx + hx), c.offX * unit));
            float dy = Math.max(-(c.cy - c.r), Math.min(height - (c.cy + c.r), c.offY * unit));
            c.cx += dx; c.cy += dy;
            c.offX = unit > 0 ? dx / unit : 0; c.offY = unit > 0 ? dy / unit : 0;
        }
    }

    // S114 PADSIZE: each control's own size k around its centre.
    private void applySizes() {
        for (Control c : controls) { c.r *= c.k; c.hw *= c.k; }
    }
    /** A control's own size (1 = the plain size; S114 PADSIZE); 0 for an unknown id. */
    public float controlSize(int id) { Control c = find(id); return c == null ? 0 : c.k; }
    /** Sets a control's own size (kept in TouchSizeSlider's range) and lays the controls out again. */
    public void setControlSize(int id, float k) {
        Control c = find(id);
        if (c == null) return;
        c.k = TouchSizeSlider.clamp(k);
        if (unit > 0) place();
    }
    /** A control's own opacity (S146: 0.05..1), or -1 while it follows the launcher's Opacity. */
    public float controlAlpha(int id) { Control c = find(id); return c == null ? -1f : c.alpha; }
    /** Sets a control's own opacity; a negative value puts it back to following the launcher's Opacity. */
    public void setControlAlpha(int id, float alpha) {
        Control c = find(id);
        if (c != null) c.alpha = alpha < 0 || !Float.isFinite(alpha) ? -1f : Math.max(0.05f, Math.min(1f, alpha));
    }
    /** True while a control is drawn and touched in a game (S146). */
    public boolean controlShown(int id) { Control c = find(id); return c != null && c.shown; }
    public void setControlShown(int id, boolean shown) { Control c = find(id); if (c != null) c.shown = shown; }
    /** True while a control holds on a tap (S146; buttons and triggers only). */
    public boolean controlSticky(int id) { Control c = find(id); return c != null && c.sticky; }
    public void setControlSticky(int id, boolean sticky) {
        Control c = find(id);
        if (c != null && buttonLike(id)) c.sticky = sticky;
    }
    /** True while a control's centre snaps to the grid as it is dragged in the editor (S146). */
    public boolean controlSnap(int id) { Control c = find(id); return c != null && c.snap; }
    public void setControlSnap(int id, boolean snap) { Control c = find(id); if (c != null) c.snap = snap; }
    /** The selected control's id, or -1 while the panel is away. */
    public int selectedControl() { return selected < 0 ? -1 : controls[selected].id; }

    public boolean editing() { return editing; }
    /** True when any control is away from its default place, size, opacity, shown, sticky or snap. */
    public boolean moved() {
        for (Control c : controls)
            if (c.offX != 0 || c.offY != 0 || c.k != 1f || c.alpha >= 0 || !c.shown || c.sticky || c.snap) return true;
        return false;
    }
    /** The editor: the pad lets go of everything (nothing reaches the game while editing). */
    public void startEdit() {
        cancel();
        editing = true;
        editStart = new float[controls.length * 7];
        for (int i = 0; i < controls.length; i++) {
            Control c = controls[i];
            editStart[7 * i] = c.offX; editStart[7 * i + 1] = c.offY; editStart[7 * i + 2] = c.k;
            editStart[7 * i + 3] = c.alpha; editStart[7 * i + 4] = c.shown ? 1 : 0;
            editStart[7 * i + 5] = c.sticky ? 1 : 0; editStart[7 * i + 6] = c.snap ? 1 : 0;
        }
        java.util.Arrays.fill(pointerEdit, EDIT_NONE);
        java.util.Arrays.fill(pointerPending, -1);
        java.util.Arrays.fill(pointerPanel, PANEL_NONE);
        selected = -1;
        panelAtTop = false;
        pinchIndex = -1;
    }
    /** Leaves the editor: keep = the new layout stays (DONE), else the one from before editing (CANCEL). */
    public void endEdit(boolean keep) {
        if (!keep && editStart != null) {
            for (int i = 0; i < controls.length; i++) {
                Control c = controls[i];
                c.offX = editStart[7 * i]; c.offY = editStart[7 * i + 1]; c.k = editStart[7 * i + 2];
                c.alpha = editStart[7 * i + 3]; c.shown = editStart[7 * i + 4] != 0;
                c.sticky = editStart[7 * i + 5] != 0; c.snap = editStart[7 * i + 6] != 0;
            }
            place();
        }
        editing = false;
        selected = -1;
        pinchIndex = -1;
        java.util.Arrays.fill(pointerControl, -1);
        java.util.Arrays.fill(pointerEdit, EDIT_NONE);
        java.util.Arrays.fill(pointerPending, -1);
        java.util.Arrays.fill(pointerPanel, PANEL_NONE);
    }
    /** Every control back to its default place and settings. */
    public void resetLayout() {
        for (Control c : controls) resetControl(c);
        place();
    }
    /** One control back to its default place and settings (RESET THIS). */
    public void resetOne(int id) {
        Control c = find(id);
        if (c == null) return;
        resetControl(c);
        place();
        if (selected >= 0 && controls[selected] == c) decidePanelSide();
    }
    private void resetControl(Control c) {
        c.offX = 0; c.offY = 0; c.k = 1f; c.alpha = -1f; c.shown = true; c.sticky = false; c.snap = false;
    }

    // The action row at the top right: RESET THIS, RESET ALL, CANCEL, DONE. Fixed widths (the Indonesian labels are
    // the long ones) so a finger's target never depends on the font that happens to draw it.
    private float[] editButton(int k) {
        float gap = 0.014f * unit, h = 0.062f * unit, top = 0.014f * unit;
        float right = width - 0.016f * unit;
        for (int i = kActionOrder.length - 1; i >= 0; i--) {
            float w = kActionWidths[kActionOrder[i]] * unit;
            if (kActionOrder[i] == k) return new float[] {right - w, top, right, top + h};
            right -= w + gap;
        }
        return new float[] {0, 0, 0, 0};
    }
    /** An action button's centre in pixels, for the PC preview's checks. */
    public float[] editButtonCentre(int k) { float[] b = editButton(k); return new float[] {(b[0] + b[2]) / 2, (b[1] + b[3]) / 2}; }
    /** An action button's box {left, top, right, bottom} in pixels, for the PC preview's checks. */
    public float[] editButtonBox(int k) { return editButton(k); }
    private int editButtonAt(float x, float y) {
        for (int k : kActionOrder) {
            float[] b = editButton(k);
            if (x >= b[0] && x <= b[2] && y >= b[1] && y <= b[3]) return k;
        }
        return EDIT_NONE;
    }

    /** The selected control's panel {left, top, right, bottom}, or null while nothing is selected. */
    public float[] panelBox() {
        if (!editing || selected < 0 || unit <= 0) return null;
        float h = kPanelH * unit;
        float top = panelAtTop ? 0.088f * unit : height - h;
        return new float[] {0, top, width, top + h};
    }
    // The panel flips to the top while the selected control sits where the bottom panel would cover it. Decided when
    // the selection changes and when a drag ends, never mid-drag (the panel must not jump under the finger).
    private void decidePanelSide() {
        if (selected < 0) { panelAtTop = false; return; }
        panelAtTop = controls[selected].cy > height - (kPanelH + 0.02f) * unit;
    }
    private void select(int index) {
        if (selected != index) {
            selected = index;
            decidePanelSide();
        }
    }
    /** A panel slider's track {left, centreY, right}: the size slider (left half) or the opacity one (right half). */
    public float[] sizeTrack() { return sliderTrack(true); }
    public float[] opacityTrack() { return sliderTrack(false); }
    private float[] sliderTrack(boolean size) {
        float[] p = panelBox();
        if (p == null) return null;
        float padX = 0.03f * unit, half = width / 2;
        float halfL = size ? padX : half + 0.015f * unit;
        float halfR = size ? half - 0.015f * unit : width - padX;
        float l = halfL + 0.185f * unit, r = halfR - 0.105f * unit;
        return new float[] {l, p[1] + 0.098f * unit, r};
    }
    /** A panel switch's whole tap area {left, top, right, bottom} (TOGGLE_*), or null when it is not offered. */
    public float[] toggleBox(int which) {
        float[] p = panelBox();
        if (p == null) return null;
        boolean stickyOffered = buttonLike(controls[selected].id);
        if (which == TOGGLE_STICKY && !stickyOffered) return null;
        float[] slots = {0.21f, 0.26f, 0.08f};  // the label's room (the Indonesian words are the long ones)
        float x = 0.03f * unit;
        for (int i = 0; i <= which; i++) {
            if (i == TOGGLE_STICKY && !stickyOffered) continue;
            float w = (slots[i] + 0.012f + 0.085f) * unit;
            if (i == which) {
                float cy = p[1] + 0.168f * unit;
                return new float[] {x, cy - 0.036f * unit, x + w, cy + 0.036f * unit};
            }
            x += w + 0.05f * unit;
        }
        return null;
    }
    private boolean inRect(float[] r, float x, float y) {
        return r != null && x >= r[0] && x <= r[2] && y >= r[1] && y <= r[3];
    }
    // What a finger on the panel holds: a slider, a switch (TOGGLE_* + 10), or nothing (the panel's own ground).
    private int panelWidgetAt(float x, float y) {
        float[] s = sizeTrack(), o = opacityTrack();
        if (Math.abs(y - s[1]) <= 0.036f * unit && x >= s[0] - 0.02f * unit && x <= s[2] + 0.02f * unit) return PANEL_SIZE;
        if (Math.abs(y - o[1]) <= 0.036f * unit && x >= o[0] - 0.02f * unit && x <= o[2] + 0.02f * unit) return PANEL_OPACITY;
        for (int i = TOGGLE_SHOWN; i <= TOGGLE_SNAP; i++)
            if (inRect(toggleBox(i), x, y)) return 10 + i;
        return PANEL_NONE;
    }
    private void grabOffsets() {
        grabOff = new float[controls.length * 2];
        for (int i = 0; i < controls.length; i++) { grabOff[2 * i] = controls[i].offX; grabOff[2 * i + 1] = controls[i].offY; }
    }
    // The grabbed control back at the offset the gesture began with, then the new size (see grabOff).
    private void sizeFromGesture(Control c, float k) {
        if (grabOff != null) {
            int i = indexOf(c.id);
            c.offX = grabOff[2 * i]; c.offY = grabOff[2 * i + 1];
        }
        setControlSize(c.id, k);
    }
    private void applyPanelSlider(int which, float x) {
        Control c = controls[panelIndex >= 0 ? panelIndex : selected];
        float[] track = which == PANEL_SIZE ? sizeTrack() : opacityTrack();
        float t = track[2] > track[0] ? Math.max(0f, Math.min(1f, (x - track[0]) / (track[2] - track[0]))) : 0.5f;
        if (which == PANEL_SIZE) sizeFromGesture(c, TouchSizeSlider.kFromT(t));
        else c.alpha = 0.05f + 0.95f * t;
    }
    private void flipToggle(int which) {
        Control c = controls[selected];
        if (which == TOGGLE_SHOWN) c.shown = !c.shown;
        else if (which == TOGGLE_STICKY) c.sticky = !c.sticky;
        else c.snap = !c.snap;
    }
    private int indexOf(int id) { for (int i = 0; i < controls.length; i++) if (controls[i].id == id) return i; return -1; }

    /** A finger went down in the editor (true = redraw). */
    public boolean editDown(int pointer, float x, float y) {
        if (!editing || pointer < 0 || pointer >= pointerControl.length) return false;
        editX[pointer] = x; editY[pointer] = y;
        pointerPanel[pointer] = PANEL_NONE;
        pointerPending[pointer] = -1;
        // The selected control's panel first: it is drawn over the controls, and a touch on it is the panel's.
        if (inRect(panelBox(), x, y)) {
            pointerControl[pointer] = -1;
            pointerEdit[pointer] = EDIT_NONE;
            int w = panelWidgetAt(x, y);
            if (w == PANEL_SIZE || w == PANEL_OPACITY) {
                pointerPanel[pointer] = w;
                panelIndex = selected;
                grabOffsets();
                applyPanelSlider(w, x);
            } else if (w >= 10) {
                flipToggle(w - 10);
            }
            return true;
        }
        // Nothing selected: the hint strip along the bottom takes its own touches.
        if (selected < 0 && y >= height - kIdleH * unit) {
            pointerControl[pointer] = -1;
            pointerEdit[pointer] = EDIT_NONE;
            return true;
        }
        // A control and an action button both under the finger (START sits partly under the row, as in PES): a tap is
        // the button, a drag moves the control, and the selection only changes once the drag is real - so RESET THIS
        // still means the control that was selected before the finger went down.
        pointerEdit[pointer] = editButtonAt(x, y);
        if (pointerEdit[pointer] == EDIT_RESET_THIS && selected < 0) pointerEdit[pointer] = EDIT_NONE;
        int best = nearestControl(x, y, 1f);
        if (best < 0 && pointerEdit[pointer] == EDIT_NONE) best = nearestControl(x, y, 1.15f);
        pointerControl[pointer] = best;
        if (best < 0) {
            boolean hid = selected >= 0 && pointerEdit[pointer] == EDIT_NONE;
            if (hid) selected = -1;
            return pointerEdit[pointer] != EDIT_NONE || hid;
        }
        if (pointerEdit[pointer] != EDIT_NONE) pointerPending[pointer] = best;
        else select(best);
        dragX0[pointer] = x; dragY0[pointer] = y;
        dragOffX0[pointer] = controls[best].offX; dragOffY0[pointer] = controls[best].offY;
        // A second finger on the same control starts a pinch.
        if (pinchIndex < 0) {
            for (int q = 0; q < pointerControl.length; q++) {
                if (q != pointer && pointerControl[q] == best && pointerPanel[q] == PANEL_NONE) {
                    pinchIndex = best;
                    pinchPtrA = q;
                    pinchPtrB = pointer;
                    pinchSpread0 = Math.max(0.02f * unit, spread(q, pointer));
                    pinchK0 = controls[best].k;
                    grabOffsets();
                    pointerEdit[q] = EDIT_NONE;
                    pointerEdit[pointer] = EDIT_NONE;
                    pointerPending[q] = -1;
                    pointerPending[pointer] = -1;
                    select(best);
                    break;
                }
            }
        }
        return true;
    }
    private float spread(int a, int b) {
        float dx = editX[a] - editX[b], dy = editY[a] - editY[b];
        return (float) Math.sqrt(dx * dx + dy * dy);
    }
    private int nearestControl(float x, float y, float slack) {
        int best = -1;
        float bestD = Float.MAX_VALUE;
        for (int i = 0; i < controls.length; i++) {
            Control c = controls[i];
            if (!c.hit(x, y, slack)) continue;
            float d = (x - c.cx) * (x - c.cx) + (y - c.cy) * (y - c.cy);
            if (d < bestD) { bestD = d; best = i; }
        }
        return best;
    }
    /** A finger moved in the editor (true = redraw). */
    public boolean editMove(int pointer, float x, float y) {
        if (!editing || pointer < 0 || pointer >= pointerControl.length) return false;
        editX[pointer] = x; editY[pointer] = y;
        if (pointerPanel[pointer] != PANEL_NONE) {
            applyPanelSlider(pointerPanel[pointer], x);
            return true;
        }
        if (pinchIndex >= 0 && (pointer == pinchPtrA || pointer == pinchPtrB)) {
            sizeFromGesture(controls[pinchIndex], pinchK0 * spread(pinchPtrA, pinchPtrB) / pinchSpread0);
            return true;
        }
        if (pointerControl[pointer] < 0 || unit <= 0) return false;
        Control dragged = controls[pointerControl[pointer]];
        if (pointerEdit[pointer] != EDIT_NONE) {  // a tap on a button until the finger has really moved
            float mx = x - dragX0[pointer], my = y - dragY0[pointer], still = 0.025f * unit;
            if (mx * mx + my * my < still * still) return false;
            pointerEdit[pointer] = EDIT_NONE;
            if (pointerPending[pointer] >= 0) select(pointerPending[pointer]);
            pointerPending[pointer] = -1;
        }
        dragged.offX = dragOffX0[pointer] + (x - dragX0[pointer]) / unit;
        dragged.offY = dragOffY0[pointer] + (y - dragY0[pointer]) / unit;
        place();
        if (dragged.snap) {  // S146: the centre on the grid (PES's 24 dp step is about this on the player's phone)
            float grid = kSnapGrid * unit;
            dragged.offX += (Math.round(dragged.cx / grid) * grid - dragged.cx) / unit;
            dragged.offY += (Math.round(dragged.cy / grid) * grid - dragged.cy) / unit;
            place();
        }
        return true;
    }
    /** A finger went up in the editor: the action button tapped (the finger went down and up on it), else EDIT_NONE. */
    public int editUp(int pointer, float x, float y) {
        if (!editing || pointer < 0 || pointer >= pointerControl.length) return EDIT_NONE;
        editX[pointer] = x; editY[pointer] = y;
        int k = pointerEdit[pointer] != EDIT_NONE && editButtonAt(x, y) == pointerEdit[pointer]
                ? pointerEdit[pointer] : EDIT_NONE;
        boolean wasDrag = pointerControl[pointer] >= 0 && pinchIndex < 0 && pointerPending[pointer] < 0;
        if (pinchIndex >= 0 && (pointer == pinchPtrA || pointer == pinchPtrB)) {
            // The pinch ends; the finger that stays drags from where it is, so the control does not jump.
            int other = pointer == pinchPtrA ? pinchPtrB : pinchPtrA;
            Control c = controls[pinchIndex];
            dragX0[other] = editX[other]; dragY0[other] = editY[other];
            dragOffX0[other] = c.offX; dragOffY0[other] = c.offY;
            pinchIndex = -1;
        }
        // A tap on a control lying under an action button, slid off the button: it still selects the control.
        if (k == EDIT_NONE && pointerPending[pointer] >= 0) select(pointerPending[pointer]);
        pointerEdit[pointer] = EDIT_NONE;
        pointerPending[pointer] = -1;
        pointerPanel[pointer] = PANEL_NONE;
        pointerControl[pointer] = -1;
        if (k == EDIT_RESET_ALL) {
            resetLayout();
            selected = -1;
        } else if (k == EDIT_RESET_THIS && selected >= 0) {
            resetOne(controls[selected].id);
        } else if (wasDrag) {
            decidePanelSide();
        }
        return k;
    }

    /** The layout as text (the file touch_layout.txt): a first line, then "NAME dx dy" in units per moved control,
     * then the keyword lines (SIZE / ALPHA / HIDE / STICKY / SNAP) for the controls that differ from their defaults. */
    public String layoutText() {
        StringBuilder sb = new StringBuilder("wwe2k14 touch layout 1\n");
        for (Control c : controls) {
            if (c.offX == 0 && c.offY == 0) continue;
            sb.append(c.name()).append(String.format(java.util.Locale.ROOT, " %.4f %.4f\n", c.offX, c.offY));
        }
        for (Control c : controls) {
            if (c.k == 1f) continue;
            sb.append("SIZE ").append(c.name()).append(String.format(java.util.Locale.ROOT, " %.4f\n", c.k));
        }
        for (Control c : controls) {
            if (c.alpha < 0) continue;
            sb.append("ALPHA ").append(c.name()).append(String.format(java.util.Locale.ROOT, " %.4f\n", c.alpha));
        }
        for (Control c : controls) if (!c.shown) sb.append("HIDE ").append(c.name()).append(" 1\n");
        for (Control c : controls) if (c.sticky) sb.append("STICKY ").append(c.name()).append(" 1\n");
        for (Control c : controls) if (c.snap) sb.append("SNAP ").append(c.name()).append(" 1\n");
        return sb.toString();
    }
    /** Places the controls from layoutText's text (unknown names and broken lines are skipped; null = defaults). */
    public void setLayoutText(String text) {
        for (Control c : controls) { resetControl(c); c.latched = false; }
        if (text != null) {
            for (String line : text.split("\n")) {
                String[] f = line.trim().split("\\s+");
                if (f.length != 3) continue;
                if (f[0].equals("SIZE") || f[0].equals("ALPHA") || f[0].equals("HIDE")
                        || f[0].equals("STICKY") || f[0].equals("SNAP")) {
                    readKeyword(f[0], f[1], f[2]);
                    continue;
                }
                for (Control c : controls) {
                    if (!c.name().equals(f[0])) continue;
                    try {
                        float x = Float.parseFloat(f[1]), y = Float.parseFloat(f[2]);
                        if (Float.isFinite(x) && Float.isFinite(y)) {
                            c.offX = Math.max(-3f, Math.min(3f, x));
                            c.offY = Math.max(-3f, Math.min(3f, y));
                        }
                    } catch (NumberFormatException ignored) {
                    }
                }
            }
        }
        if (unit > 0) place();
    }
    // A keyword line of the saved layout (a broken one is skipped).
    private void readKeyword(String keyword, String name, String value) {
        for (Control c : controls) {
            if (!c.name().equals(name)) continue;
            try {
                if (keyword.equals("SIZE")) {
                    float v = Float.parseFloat(value);
                    if (Float.isFinite(v)) c.k = TouchSizeSlider.clamp(v);
                } else if (keyword.equals("ALPHA")) {
                    float v = Float.parseFloat(value);
                    if (Float.isFinite(v)) c.alpha = Math.max(0.05f, Math.min(1f, v));
                } else if (value.equals("1") || value.equals("0")) {
                    boolean on = value.equals("1");
                    if (keyword.equals("HIDE")) c.shown = !on;
                    else if (keyword.equals("STICKY")) { if (buttonLike(c.id)) c.sticky = on; }
                    else c.snap = on;
                }
            } catch (NumberFormatException ignored) {
            }
        }
    }

    // ------------------------------------------------------------------ touches

    /** A finger went down / moved (true = the pad state changed). */
    public boolean down(int pointer, float x, float y) {
        if (pointer < 0 || pointer >= pointerControl.length) return false;
        int best = -1;
        float bestD = Float.MAX_VALUE;
        // The nearest shown control within reach (sticks and the d-pad reach further: thumbs land loosely).
        for (int i = 0; i < controls.length; i++) {
            Control c = controls[i];
            if (!c.shown) continue;  // S146: a hidden control is not there to touch
            float slack = (c.id == LSTICK || c.id == RSTICK) ? 1.5f : c.id == DPAD ? 1.35f : 1.35f;
            if (!c.hit(x, y, slack)) continue;
            float d = (x - c.cx) * (x - c.cx) + (y - c.cy) * (y - c.cy);
            if (d < bestD) { bestD = d; best = i; }
        }
        pointerX[pointer] = x;
        pointerY[pointer] = y;
        // S146: a sticky control holds on the tap and lets go on the next; the finger itself holds nothing.
        if (best >= 0 && controls[best].sticky && buttonLike(controls[best].id)) {
            controls[best].latched = !controls[best].latched;
            pointerControl[pointer] = -1;
            return update();
        }
        pointerControl[pointer] = best;
        return update();
    }
    public boolean move(int pointer, float x, float y) {
        if (pointer < 0 || pointer >= pointerControl.length || pointerControl[pointer] < 0) return false;
        pointerX[pointer] = x;
        pointerY[pointer] = y;
        return update();
    }
    public boolean up(int pointer) {
        if (pointer < 0 || pointer >= pointerControl.length) return false;
        pointerControl[pointer] = -1;
        return update();
    }
    /** All fingers gone (the view lost its touches): sticky holds let go too. */
    public boolean cancel() {
        java.util.Arrays.fill(pointerControl, -1);
        for (Control c : controls) c.latched = false;
        return update();
    }

    /** Recomputes the pad from the fingers. True when something changed. */
    private boolean update() {
        int nb = 0;
        float nlx = 0, nly = 0, nrx = 0, nry = 0, nlt = 0, nrt = 0;
        for (int p = 0; p < pointerControl.length; p++) {
            if (pointerControl[p] < 0) continue;
            Control c = controls[pointerControl[p]];
            float x = pointerX[p], y = pointerY[p];
            switch (c.id) {
                case LSTICK: case RSTICK: {
                    float dx = (x - c.cx) / c.r, dy = (y - c.cy) / c.r;
                    float len = (float) Math.sqrt(dx * dx + dy * dy);
                    if (len > 1) { dx /= len; dy /= len; }
                    if (c.id == LSTICK) { nlx = dx; nly = dy; } else { nrx = dx; nry = dy; }
                    break;
                }
                case DPAD: {
                    float dx = x - c.cx, dy = y - c.cy;
                    float dead = c.r * 0.22f;
                    if (dx * dx + dy * dy < dead * dead) break;
                    double a = Math.toDegrees(Math.atan2(dy, dx));  // 0 = right, 90 = down
                    // Eight directions: each 45 degrees wide, the diagonals press both.
                    if (a > -67.5 && a < 67.5) nb |= 1 << RIGHT;
                    if (a > 22.5 && a < 157.5) nb |= 1 << DOWN;
                    if (a > 112.5 || a < -112.5) nb |= 1 << LEFT;
                    if (a > -157.5 && a < -22.5) nb |= 1 << UP;
                    break;
                }
                case LT: if (c.hit(x, y, 1.6f)) nlt = 1; break;
                case RT: if (c.hit(x, y, 1.6f)) nrt = 1; break;
                default:
                    // A button stays pressed while the finger is on it (sliding off lets go).
                    if (c.hit(x, y, 1.6f)) nb |= 1 << c.id;
                    break;
            }
        }
        // S146: sticky holds stay down until the next tap on the control (or cancel / the editor).
        for (Control c : controls) {
            if (!c.latched || !c.shown) continue;
            if (c.id == LT) nlt = 1;
            else if (c.id == RT) nrt = 1;
            else if (buttonLike(c.id)) nb |= 1 << c.id;
        }
        boolean changed = nb != buttons || nlx != lx || nly != ly || nrx != rx || nry != ry || nlt != lt || nrt != rt;
        buttons = nb; lx = nlx; ly = nly; rx = nrx; ry = nry; lt = nlt; rt = nrt;
        return changed;
    }

    public int buttons() { return buttons; }
    public float lx() { return lx; }
    public float ly() { return ly; }
    public float rx() { return rx; }
    public float ry() { return ry; }
    public float lt() { return lt; }
    public float rt() { return rt; }

    // ------------------------------------------------------------------ drawing

    private int a(int argb, float k) {
        int alpha8 = Math.round(((argb >>> 24) & 0xFF) * k * curAlpha);
        return (alpha8 << 24) | (argb & 0xFFFFFF);
    }
    // This control's opacity now: its own, or the launcher's. In the editor nothing is fainter than 0.28 (so a
    // nearly invisible control can still be found) and a hidden control is faded further, as in PES.
    private float drawAlpha(Control c) {
        float alpha = c.alpha >= 0 ? c.alpha : globalAlpha;
        if (!editing) return alpha;
        return Math.max(0.28f, alpha) * (c.shown ? 1f : 0.45f);
    }

    public void draw(Painter p) {
        float H = unit, stroke = Math.max(1.5f, 0.0055f * H * scale);
        // (No background bands: b44 drew rings of light from the bottom corners; Jarrod, 2026-10-28: "a little extreme
        // we should remove them".)
        if (editing) p.roundRect(0, 0, width, height, 0, 0x73000000, true, 0);  // the game dimmed behind the editor
        for (Control c : controls) {
            if (!c.shown && !editing) continue;  // S146: hidden in a game, faded in the editor
            curAlpha = drawAlpha(c);
            int line = a(0xE6FFFFFF, 1), pressedFill = a(0x55FFFFFF, 1);
            switch (c.id) {
                case LSTICK: case RSTICK: {
                    boolean left = c.id == LSTICK;
                    float kx = left ? lx : rx, ky = left ? ly : ry;
                    p.circle(c.cx, c.cy, c.r, a(0x30FFFFFF, 1), true, 0);
                    p.circle(c.cx, c.cy, c.r, a(0x99FFFFFF, 1), false, stroke);
                    float kr = c.r * 0.45f;
                    float kcx = c.cx + kx * (c.r - kr * 0.6f), kcy = c.cy + ky * (c.r - kr * 0.6f);
                    p.circle(kcx, kcy, kr, a(0x66FFFFFF, 1), true, 0);
                    p.circle(kcx, kcy, kr, line, false, stroke * 1.4f);
                    break;
                }
                case DPAD: drawDpad(p, c, line, pressedFill, stroke); break;
                case A: case B: case X: case Y: {
                    boolean on = (buttons & (1 << c.id)) != 0;
                    int color = faceColor(c);
                    p.circle(c.cx, c.cy, c.r, on ? a(color, 0.55f) : a(0x40000000, 1), true, 0);
                    p.circle(c.cx, c.cy, c.r, a(color, 1), false, stroke * 1.2f);
                    if (buttonStyle == BUTTON_STYLE_PLAYSTATION) drawPsSymbol(p, c, a(color, 1));
                    else p.text(c.label, c.cx, c.cy, c.r * 0.95f, a(color, 1));
                    break;
                }
                case LT: case RT: case LB: case RB: case BACK: case START: {
                    boolean on = c.id == LT ? lt > 0 : c.id == RT ? rt > 0 : (buttons & (1 << c.id)) != 0;
                    p.roundRect(c.cx - c.hw, c.cy - c.r, c.cx + c.hw, c.cy + c.r, c.r * 0.6f,
                            on ? pressedFill : a(0x40000000, 1), true, 0);
                    p.roundRect(c.cx - c.hw, c.cy - c.r, c.cx + c.hw, c.cy + c.r, c.r * 0.6f, line, false, stroke);
                    String label = displayLabel(c);
                    p.text(label, c.cx, c.cy, c.r * (label.length() > 2 ? 0.8f : 1.0f), pillTextColor(c, line));
                    break;
                }
                case L3: case R3: {
                    boolean on = (buttons & (1 << c.id)) != 0;
                    p.circle(c.cx, c.cy, c.r, on ? pressedFill : a(0x40000000, 1), true, 0);
                    p.circle(c.cx, c.cy, c.r, line, false, stroke);
                    p.text(c.label, c.cx, c.cy, c.r * 0.8f, line);
                    break;
                }
                default: break;
            }
            // S146: a sticky hold shows a dot, so a held button never looks like a stuck one.
            if (c.latched)
                p.circle(c.cx, c.cy - c.r * 0.55f, Math.max(0.008f * unit, c.r * 0.18f), a(0xFF38BDF8, 1), true, 0);
        }
        if (editing) drawEdit(p, stroke);
    }

    // The editor on top: an outline per control (yellow while dragged, red where it overlaps another control or the
    // action row, green on the selected one), the selected control's panel or the hint strip, and the action row.
    // Not faded by the Opacity setting.
    private void drawEdit(Painter p, float stroke) {
        java.util.List<Object[]> b = boxes();
        for (int i = 0; i < controls.length; i++) {
            Control c = controls[i];
            float[] q = (float[]) b.get(i)[1];
            boolean clash = false;
            for (int j = 0; j < controls.length && !clash; j++) {
                if (j == i) continue;
                float[] o = (float[]) b.get(j)[1];
                clash = q[0] < o[2] && o[0] < q[2] && q[1] < o[3] && o[1] < q[3];
            }
            // The action row and the panel are editor chrome, drawn over the controls for the moment: overlapping
            // them is no clash (START sits partly under the row in the default layout, as in PES).
            boolean dragged = false;
            for (int pc : pointerControl) dragged |= pc == i;
            int color = dragged ? 0xFFFFD54A : clash ? 0xFFFF4D4D : i == selected ? 0xFF58C472 : 0x99FFFFFF;
            float pad = 0.012f * unit, hx = c.halfWidth() + pad, hy = c.r + pad;
            float w = stroke * (i == selected ? 1.7f : 1.3f);
            if (c.hw > 0) p.roundRect(c.cx - hx, c.cy - hy, c.cx + hx, c.cy + hy, hy * 0.6f, color, false, w);
            else p.circle(c.cx, c.cy, c.r + pad, color, false, w);
        }
        if (selected >= 0) drawPanel(p, stroke);
        else drawIdleStrip(p);
        String[] labels = indonesian ? kActionLabelsId : kActionLabels;
        for (int k : kActionOrder) {
            float[] r = editButton(k);
            boolean down = false;
            for (int pe : pointerEdit) down |= pe == k;
            boolean dim = k == EDIT_RESET_THIS && selected < 0;
            int fill = k == EDIT_DONE ? (down ? 0xFFBF2630 : 0xFF8C1C21) : (down ? 0xFF4A4E57 : 0xE62A2D33);
            float rad = (r[3] - r[1]) * 0.3f;
            p.roundRect(r[0], r[1], r[2], r[3], rad, fill, true, 0);
            p.roundRect(r[0], r[1], r[2], r[3], rad, dim ? 0x66FFFFFF : 0xE6FFFFFF, false, stroke);
            p.text(labels[k], (r[0] + r[2]) / 2, (r[1] + r[3]) / 2, 0.029f * unit, dim ? 0x99FFFFFF : 0xFFFFFFFF);
        }
    }

    private void textLeft(Painter p, String s, float x, float cy, float size, int argb) {
        p.text(s, x + p.textWidth(s, size) / 2, cy, size, argb);
    }
    // The selected control's name for the panel's title (the PlayStation names in PlayStation style).
    private String titleName(Control c) {
        switch (c.id) {
            case LSTICK: return t("LEFT STICK", "STIK KIRI");
            case RSTICK: return t("RIGHT STICK", "STIK KANAN");
            case DPAD: return "D-PAD";
            default: return displayLabel(c);
        }
    }
    private void drawIdleStrip(Painter p) {
        float top = height - kIdleH * unit;
        p.roundRect(0, top, width, height, 0, 0xE61E2126, true, 0);
        p.line(0, top, width, top, 0x40FFFFFF, Math.max(1f, 0.0015f * unit));
        p.text(t("Touch a control to select it. Drag to move it, pinch to resize it.",
                        "Sentuh sebuah kontrol untuk memilihnya. Seret untuk memindahkannya, cubit untuk mengubah ukurannya."),
                width / 2, top + kIdleH * unit / 2, 0.0275f * unit, 0xFFFFFFFF);
    }
    private void drawPanel(Painter p, float stroke) {
        Control c = controls[selected];
        float[] box = panelBox();
        float padX = 0.03f * unit;
        p.roundRect(box[0], box[1], box[2], box[3], 0, 0xE61E2126, true, 0);
        p.line(0, box[1], width, box[1], 0x40FFFFFF, Math.max(1f, 0.0015f * unit));
        textLeft(p, titleName(c) + t(" \u2014 drag to move, pinch to resize",
                        " \u2014 seret untuk memindah, cubit untuk mengubah ukuran"),
                padX, box[1] + 0.034f * unit, 0.037f * unit, 0xFFFFFFFF);
        drawPanelSlider(p, stroke, true, t("Size", "Ukuran"),
                TouchSizeSlider.tFromK(c.k), Math.round(c.k * 100) + "%", true);
        float alpha = c.alpha >= 0 ? c.alpha : globalAlpha;
        drawPanelSlider(p, stroke, false, t("Opacity", "Opasitas"),
                (alpha - 0.05f) / 0.95f, Math.round(alpha * 100) + "%", false);
        drawToggle(p, TOGGLE_SHOWN, t("Shown", "Ditampilkan"), c.shown);
        if (buttonLike(c.id)) drawToggle(p, TOGGLE_STICKY, t("Sticky", "Tetap tertekan"), c.sticky);
        drawToggle(p, TOGGLE_SNAP, "Snap", c.snap);
        textLeft(p, t("Hidden controls are shown faded here so they can be turned back on.",
                        "Kontrol yang tersembunyi ditampilkan samar di sini supaya bisa diaktifkan lagi."),
                padX, box[1] + 0.222f * unit, 0.025f * unit, 0xB3FFFFFF);
    }
    private void drawPanelSlider(Painter p, float stroke, boolean size, String label, float t, String value,
                                 boolean centreTick) {
        float[] track = size ? sizeTrack() : opacityTrack();
        float cy = track[1], halfL = size ? 0.03f * unit : width / 2 + 0.015f * unit;
        textLeft(p, label, halfL, cy, 0.032f * unit, 0xFFFFFFFF);
        float knobX = track[0] + (track[2] - track[0]) * Math.max(0f, Math.min(1f, t));
        p.line(track[0], cy, track[2], cy, 0x99FFFFFF, stroke * 1.4f);
        if (centreTick) {
            float mid = (track[0] + track[2]) / 2;
            p.line(mid, cy - 0.016f * unit, mid, cy + 0.016f * unit, 0x99FFFFFF, stroke);
        }
        p.line(track[0], cy, knobX, cy, 0xFFFFD54A, stroke * 1.8f);
        p.circle(knobX, cy, 0.021f * unit, 0xFFFFD54A, true, 0);
        float percentCx = track[2] + 0.015f * unit + 0.045f * unit;
        p.text(value, percentCx, cy, 0.032f * unit, 0xFFFFFFFF);
    }
    private void drawToggle(Painter p, int which, String label, boolean on) {
        float[] box = toggleBox(which);
        float cy = (box[1] + box[3]) / 2;
        textLeft(p, label, box[0], cy, 0.032f * unit, 0xFFFFFFFF);
        float w = 0.085f * unit, h = 0.042f * unit, l = box[2] - w, top = cy - h / 2;
        p.roundRect(l, top, l + w, top + h, h / 2, on ? 0xFF8A6D00 : 0xFF4A4E57, true, 0);
        float knobR = h * 0.4f;
        p.circle(on ? l + w - h / 2 : l + h / 2, cy, knobR, on ? 0xFFFFD54A : 0xFFC9CDD3, true, 0);
    }

    // S141 (button style): the PlayStation shapes, drawn with lines and a circle (PES's drawPsSymbol) - no text
    // glyphs, whose font is not guaranteed to have them. s is the symbol's half size.
    private void drawPsSymbol(Painter p, Control c, int color) {
        float s = c.r * 0.55f, w = Math.max(1.5f, s * 0.32f);
        switch (c.id) {
            case A:  // cross: two diagonal lines
                p.line(c.cx - s, c.cy - s, c.cx + s, c.cy + s, color, w);
                p.line(c.cx - s, c.cy + s, c.cx + s, c.cy - s, color, w);
                break;
            case B:  // circle
                p.circle(c.cx, c.cy, s, color, false, w);
                break;
            case X: {  // square: four lines
                float q = s * 0.9f;
                p.line(c.cx - q, c.cy - q, c.cx + q, c.cy - q, color, w);
                p.line(c.cx + q, c.cy - q, c.cx + q, c.cy + q, color, w);
                p.line(c.cx + q, c.cy + q, c.cx - q, c.cy + q, color, w);
                p.line(c.cx - q, c.cy + q, c.cx - q, c.cy - q, color, w);
                break;
            }
            default: {  // triangle: three lines
                float x0 = c.cx, y0 = c.cy - s * 1.05f, x1 = c.cx + s * 1.1f, y1 = c.cy + s * 0.85f, x2 = c.cx - s * 1.1f;
                p.line(x0, y0, x1, y1, color, w);
                p.line(x1, y1, x2, y1, color, w);
                p.line(x2, y1, x0, y0, color, w);
                break;
            }
        }
    }

    private void drawDpad(Painter p, Control c, int line, int pressedFill, float stroke) {
        float arm = c.r, half = c.r * 0.34f;
        int[] dirs = {UP, DOWN, LEFT, RIGHT};
        for (int d : dirs) {
            float l, t, r, b;
            switch (d) {
                case UP: l = c.cx - half; r = c.cx + half; t = c.cy - arm; b = c.cy - half; break;
                case DOWN: l = c.cx - half; r = c.cx + half; t = c.cy + half; b = c.cy + arm; break;
                case LEFT: l = c.cx - arm; r = c.cx - half; t = c.cy - half; b = c.cy + half; break;
                default: l = c.cx + half; r = c.cx + arm; t = c.cy - half; b = c.cy + half; break;
            }
            boolean on = (buttons & (1 << d)) != 0;
            p.roundRect(l, t, r, b, half * 0.25f, on ? pressedFill : a(0x40000000, 1), true, 0);
        }
        // The cross's outline (one path of twelve edges, drawn as lines).
        float[][] pts = {
            {c.cx - half, c.cy - arm}, {c.cx + half, c.cy - arm}, {c.cx + half, c.cy - half}, {c.cx + arm, c.cy - half},
            {c.cx + arm, c.cy + half}, {c.cx + half, c.cy + half}, {c.cx + half, c.cy + arm}, {c.cx - half, c.cy + arm},
            {c.cx - half, c.cy + half}, {c.cx - arm, c.cy + half}, {c.cx - arm, c.cy - half}, {c.cx - half, c.cy - half}};
        for (int i = 0; i < pts.length; i++) {
            float[] q0 = pts[i], q1 = pts[(i + 1) % pts.length];
            p.line(q0[0], q0[1], q1[0], q1[1], line, stroke);
        }
    }
}
