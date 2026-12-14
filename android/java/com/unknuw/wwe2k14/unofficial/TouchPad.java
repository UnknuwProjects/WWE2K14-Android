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
// and a panel for that control opens - its name, a size slider, an opacity slider, and Shown / Sticky / Snap switches.
// Two fingers on one control pinch it bigger or smaller. Every control also moves and sizes on its own now, the face
// buttons included (they used to move as one; a layout saved then still loads to the same places, as it named all
// four). Per control the layout file can now also carry "ALPHA NAME v" (its own opacity; no line = the launcher's
// Opacity), "HIDE NAME 1" (not drawn and not touched in a game, drawn faded here so it can be turned back on),
// "STICKY NAME 1" (tap to hold, tap again to let go) and "SNAP NAME 1" (its centre snaps to a grid while it is
// dragged). The keyword lines are three fields whose first is no control's name, so an older build reads the file
// and skips them, as with SIZE.
//
// S159 (the editor redesigned around a centre card, plus combo buttons): the S146 panel was a strip across the whole
// screen, so it covered the controls along one edge and swallowed their touches; the card floats in the middle
// instead, where no control sits by default, moves aside when the selected control is dragged under it, and fades
// out of the touch path while a control is dragged or pinched. Nothing selected shows a teaching card (the three
// steps, Add combo, Reset all); Reset all, discarding unsaved changes and deleting a combo ask first. The sliders
// keep their percent figures and gain - / + steppers; the switches are whole rows with a word for their state.
// A combo is a gold pill of the player's own making (up to four): one tap presses two or more buttons together,
// triggers included. It is an ordinary control for size, opacity, shown, sticky, snap and dragging, saved as one
// eight-field "COMBO" line an older build skips whole (it only reads three-field lines), so the rest of the layout
// still loads there. The editor's words follow the launcher's language (TouchOverlay keeps the flag in step).
//
// S166 (editor evidence): a combo made, changed or deleted queues one plain line in
// drainEditorEvents(); the view writes them to logs/touch_editor.txt, which the report zip
// carries, so a phone report proves the editor ran. Log-only: no control changes for it.
package com.unknuw.wwe2k14.unofficial;

public final class TouchPad {

    /** What TouchPad draws with (Android Canvas on the phone, Java2D in the preview). Colours are ARGB. */
    public interface Painter {
        void circle(float cx, float cy, float r, int argb, boolean fill, float stroke);
        void roundRect(float l, float t, float r, float b, float radius, int argb, boolean fill, float stroke);
        void line(float x0, float y0, float x1, float y1, int argb, float stroke);
        void text(String s, float cx, float cy, float size, int argb);
        /** How wide text draws at this size, so the editor's card can left-align its labels. */
        float textWidth(String s, float size);
    }

    // SDL_GamepadButton numbers (src/android_touch.h): the bit of each button in buttons().
    public static final int A = 0, B = 1, X = 2, Y = 3, BACK = 4, START = 6, L3 = 7, R3 = 8, LB = 9, RB = 10,
            UP = 11, DOWN = 12, LEFT = 13, RIGHT = 14;
    // Controls that are not buttons in SDL's sense.
    public static final int LT = 100, RT = 101, LSTICK = 102, RSTICK = 103, DPAD = 104;
    // S159: the player's combo pills. Their ids are never a button bit (1 << id would wrap onto a real button);
    // update() gives them their own branch and lights the members' bits instead.
    public static final int COMBO1 = 200;
    public static final int kMaxCombos = 4;
    static final float kMinAspect = 1.65f;

    private static final int GREEN = 0xFF6CC24A, RED = 0xFFE5533D, BLUE = 0xFF3B8EDE, YELLOW = 0xFFE8C23A;

    // S141 (button style): PlayStation's button colours (PES's TouchOverlayView): the cross blue, the circle red, the
    // square pink, the triangle green; the triggers blue (L2) and rose (R2). The bumpers' grey is PES's fill colour,
    // not a text colour, so L1 / R1 keep the white label.
    private static final int PS_CROSS = 0xFF3B5BA9, PS_CIRCLE = 0xFFB4232F, PS_SQUARE = 0xFF9D3F8C,
            PS_TRIANGLE = 0xFF1E8C6B, PS_LT = 0xFF0EA5E9, PS_RT = 0xFFE11D48;

    // S159: the editor card's colours. State is never colour alone: switches carry an On / Off word, picked combo
    // chips a tick, and a disabled button is dimmed and does not answer.
    private static final int CARD_BG = 0xF2181E2E, CARD_EDGE = 0xFF4A5C80, ROW_BG = 0xFF222A3E,
            ROW_EDGE = 0xFF465470, INK = 0xFFF0F4FC, INK2 = 0xFFA8B4CA, INK3 = 0xFF74809C,
            TEAL = 0xFF2DD4BF, TEAL_DARK = 0xFF0B3D36, ON_TEAL = 0xFF062E2A, RING = 0xFF7EE787,
            GOLD = 0xFFFACC15, GOLD_BG = 0xFF342208, DANGER = 0xFFF87171;

    /** The button style: Xbox letters, or PlayStation shapes. Out of range reads as Xbox. */
    public static final int BUTTON_STYLE_XBOX = 0, BUTTON_STYLE_PLAYSTATION = 1;
    private int buttonStyle = BUTTON_STYLE_XBOX;

    /** The button style drawn (the layout and the game buttons are the same either way). */
    public int buttonStyle() { return buttonStyle; }
    public void setButtonStyle(int style) {
        int next = style == BUTTON_STYLE_PLAYSTATION ? BUTTON_STYLE_PLAYSTATION : BUTTON_STYLE_XBOX;
        if (next == buttonStyle) return;
        buttonStyle = next;
        if (unit > 0) place();  // a combo pill's width follows its label, which follows the style
    }
    private boolean ps() { return buttonStyle == BUTTON_STYLE_PLAYSTATION; }

    /** The label drawn for a control: the PlayStation name in PlayStation style, else its Xbox label. The face
     * buttons draw shapes instead of text in PlayStation style (drawPsSymbol), so they are not listed here. */
    private String displayLabel(Control c) {
        if (!ps()) return c.label;
        switch (c.id) {
            case LT: return "L2";
            case LB: return "L1";
            case RT: return "R2";
            case RB: return "R1";
            default: return c.label;
        }
    }
    /** A face button's colour: its PlayStation colour in PlayStation style, else its Xbox colour. */
    private int faceColor(Control c) { return faceColorOf(c.id, c.color); }
    private int faceColorOf(int id, int xboxColor) {
        if (!ps()) return xboxColor;
        switch (id) {
            case A: return PS_CROSS;
            case B: return PS_CIRCLE;
            case X: return PS_SQUARE;
            default: return PS_TRIANGLE;  // Y
        }
    }
    /** A pill's label colour: the trigger's PlayStation colour in PlayStation style, else the white line colour. */
    private int pillTextColor(Control c, int line) {
        if (!ps()) return line;
        if (c.id == LT) return a(PS_LT, 1);
        if (c.id == RT) return a(PS_RT, 1);
        return line;
    }

    /** One control: where it is (pixels, set by layout()) and how it looks. A combo (S159) is one too, with the
     * buttons it presses and the home its offset is measured from (it has no default place of its own). */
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
        boolean sticky;         // S146: tap to hold, tap again to let go (buttons, triggers and combos)
        boolean snap;           // S146: the centre snaps to a grid while it is dragged in the editor
        boolean latched;        // S146: held by a sticky tap right now (never saved)
        int[] members;          // S159, combos only: the button ids one tap presses (LT / RT / button bits)
        int comboMask;          // S159: the members' button bits, ready to OR into buttons()
        boolean comboLt, comboRt;
        float homeX, homeY;     // S159, combos only: the centre before the offset, in units from the left / top
        Control(int id, String label, int color) { this.id = id; this.label = label; this.color = color; }
        Control(Control o) {
            this(o.id, o.label, o.color);
            cx = o.cx; cy = o.cy; r = o.r; hw = o.hw; offX = o.offX; offY = o.offY; k = o.k; alpha = o.alpha;
            shown = o.shown; sticky = o.sticky; snap = o.snap;
            members = o.members == null ? null : o.members.clone();
            comboMask = o.comboMask; comboLt = o.comboLt; comboRt = o.comboRt; homeX = o.homeX; homeY = o.homeY;
        }
        boolean isCombo() { return id >= COMBO1; }
        float halfWidth() { return hw > 0 ? hw : r; }
        String name() {
            if (isCombo()) return "COMBO" + (id - COMBO1 + 1);
            return !label.isEmpty() ? label : id == LSTICK ? "LSTICK" : id == RSTICK ? "RSTICK" : "DPAD";
        }
        boolean hit(float x, float y, float slack) {
            if (hw > 0) return Math.abs(x - cx) <= hw * slack && Math.abs(y - cy) <= r * slack;
            float dx = x - cx, dy = y - cy, rr = r * slack;
            return dx * dx + dy * dy <= rr * rr;
        }
        void setMembers(int[] ids) {
            members = ids.clone();
            comboMask = 0; comboLt = false; comboRt = false;
            for (int m : ids) {
                if (m == LT) comboLt = true;
                else if (m == RT) comboRt = true;
                else comboMask |= 1 << m;  // m is an SDL button number here, never a combo id
            }
        }
    }

    // The fifteen built-in controls, then any combos the player made (S159). Indices are what the fingers and the
    // selection hold, so combos are only added or removed on a tap that ends, never under a held finger.
    private final java.util.ArrayList<Control> controls = new java.util.ArrayList<>(java.util.Arrays.asList(
        new Control(LT, "LT", 0), new Control(LB, "LB", 0), new Control(RT, "RT", 0), new Control(RB, "RB", 0),
        new Control(LSTICK, "", 0), new Control(RSTICK, "", 0), new Control(DPAD, "", 0),
        new Control(A, "A", GREEN), new Control(B, "B", RED), new Control(X, "X", BLUE), new Control(Y, "Y", YELLOW),
        new Control(L3, "L3", 0), new Control(R3, "R3", 0), new Control(BACK, "VIEW", 0), new Control(START, "START", 0)));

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
        if (editing) decideCard();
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
                default:
                    if (c.isCombo()) {  // S159: the gold pill, as wide as its label needs
                        c.cx = c.homeX * unit;
                        c.cy = c.homeY * unit;
                        c.r = 0.052f * s * unit;
                        c.hw = comboHalfWidth(c) * s * unit;
                    }
                    break;
            }
        }
    }
    /** Every built-in control on the screen and none overlapping another (boxes: a round control's square). Hidden
     * controls count too (S146): hiding one must not make the rest grow. Combos do not count (S159): one the player
     * parked over another control must not shrink everything when the layout loads. */
    private boolean fits() {
        for (int i = 0; i < controls.size(); i++) {
            Control c = controls.get(i);
            if (c.isCombo()) continue;
            float[] p = boxOf(c);
            if (p[0] < 0 || p[1] < 0 || p[2] > width || p[3] > height) return false;
            for (int j = i + 1; j < controls.size(); j++) {
                Control d = controls.get(j);
                if (d.isCombo()) continue;
                float[] q = boxOf(d);
                if (p[0] < q[2] && q[0] < p[2] && p[1] < q[3] && q[1] < p[3]) return false;
            }
        }
        return true;
    }
    private float[] boxOf(Control c) {
        float hx = c.halfWidth();
        return new float[] {c.cx - hx, c.cy - c.r, c.cx + hx, c.cy + c.r};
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
            out.add(new Object[] {c.name(), boxOf(c)});
        }
        return out;
    }
    /** How many combo pills the player has made (S159). */
    public int comboCount() {
        int n = 0;
        for (Control c : controls) if (c.isCombo()) n++;
        return n;
    }

    // S166: one line per combo made, changed or deleted, for logs/touch_editor.txt (the view
    // drains and writes them; this class stays free of Android and file code, as the checks
    // run it on the PC). The members use their saved Xbox names (LT+X), whatever the button
    // style or language on screen, so the line reads the same in every report.
    private final java.util.ArrayList<String> editorEvents = new java.util.ArrayList<>();
    /** The combo lines queued since the last drain, oldest first; empty when nothing happened. */
    public java.util.List<String> drainEditorEvents() {
        if (editorEvents.isEmpty()) return java.util.Collections.emptyList();
        java.util.List<String> out = new java.util.ArrayList<>(editorEvents);
        editorEvents.clear();
        return out;
    }
    private static String comboLabel(int[] members) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < members.length; i++) {
            if (i > 0) sb.append('+');
            sb.append(memberSaveName(members[i]));
        }
        return sb.toString();
    }

    // ------------------------------------------------------------------ names (S159)

    /** A button's name in the card and the combo picker, in the player's language and button style. */
    private String memberName(int id) {
        switch (id) {
            case LT: return ps() ? "L2" : "LT";
            case LB: return ps() ? "L1" : "LB";
            case RT: return ps() ? "R2" : "RT";
            case RB: return ps() ? "R1" : "RB";
            case Y: return ps() ? t("Triangle", "Segitiga") : "Y";
            case X: return ps() ? t("Square", "Kotak") : "X";
            case B: return ps() ? t("Circle", "Lingkaran") : "B";
            case A: return ps() ? t("Cross", "Silang") : "A";
            case UP: return t("D-Up", "D-Atas");
            case DOWN: return t("D-Down", "D-Bawah");
            case LEFT: return t("D-Left", "D-Kiri");
            case RIGHT: return t("D-Right", "D-Kanan");
            case L3: return "L3";
            case R3: return "R3";
            case BACK: return ps() ? "Select" : "View";
            case START: return "Start";
            default: return "";
        }
    }
    /** The short token a combo pill draws for one member: a PlayStation shape or a d-pad arrow is drawn with lines
     * (no text glyph is trusted), the rest is this text. */
    private String memberToken(int id) {
        switch (id) {
            case LT: return ps() ? "L2" : "LT";
            case LB: return ps() ? "L1" : "LB";
            case RT: return ps() ? "R2" : "RT";
            case RB: return ps() ? "R1" : "RB";
            case A: return "A";
            case B: return "B";
            case X: return "X";
            case Y: return "Y";
            case L3: return "L3";
            case R3: return "R3";
            case BACK: return ps() ? "SELECT" : "VIEW";
            case START: return "START";
            default: return "";
        }
    }
    private boolean tokenIsShape(int id) { return ps() && (id == A || id == B || id == X || id == Y); }
    private boolean tokenIsArrow(int id) { return id == UP || id == DOWN || id == LEFT || id == RIGHT; }
    /** A combo pill's half width in units (before Size and its own k), from the label it will draw. */
    private float comboHalfWidth(Control c) {
        float w = 0.05f;  // the pill's own padding
        for (int i = 0; i < c.members.length; i++) {
            if (i > 0) w += 0.045f;  // " + "
            int m = c.members[i];
            w += tokenIsShape(m) || tokenIsArrow(m) ? 0.05f : memberToken(m).length() * 0.024f;
        }
        return Math.max(0.105f, Math.min(0.20f, w / 2));
    }
    /** A combo's members as words, for the card ("L2 + Kotak"). */
    private String membersText(int[] members) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < members.length; i++) {
            if (i > 0) sb.append(" + ");
            sb.append(memberName(members[i]));
        }
        return sb.toString();
    }
    // The name a member is saved under in touch_layout.txt (always the Xbox name, whatever the style).
    private static String memberSaveName(int id) {
        switch (id) {
            case LT: return "LT";
            case LB: return "LB";
            case RT: return "RT";
            case RB: return "RB";
            case A: return "A";
            case B: return "B";
            case X: return "X";
            case Y: return "Y";
            case L3: return "L3";
            case R3: return "R3";
            case BACK: return "VIEW";
            case START: return "START";
            case UP: return "UP";
            case DOWN: return "DOWN";
            case LEFT: return "LEFT";
            case RIGHT: return "RIGHT";
            default: return "";
        }
    }
    private static int memberFromSaveName(String name) {
        switch (name) {
            case "LT": return LT;
            case "LB": return LB;
            case "RT": return RT;
            case "RB": return RB;
            case "A": return A;
            case "B": return B;
            case "X": return X;
            case "Y": return Y;
            case "L3": return L3;
            case "R3": return R3;
            case "VIEW": return BACK;
            case "START": return START;
            case "UP": return UP;
            case "DOWN": return DOWN;
            case "LEFT": return LEFT;
            case "RIGHT": return RIGHT;
            default: return -1;
        }
    }
    // What the combo picker offers, in its grid order. View / Start and the sticks are not offered (a combo is for
    // buttons pressed together in play); the layout parser still reads them, so a hand-made line keeps working.
    private static final int[] kPickerMembers = {LT, LB, RB, RT, Y, X, B, A, UP, DOWN, LEFT, RIGHT, L3, R3};

    // ------------------------------------------------------------------ the editor (Session 74, S146, S159)

    /** What a tap in the editor did (editUp). The resets have already happened; a tap that only opened a
     * confirmation says EDIT_NONE, and the confirming tap says what it confirmed. */
    public static final int EDIT_NONE = 0, EDIT_DONE = 1, EDIT_RESET_ALL = 2, EDIT_CANCEL = 3, EDIT_RESET_THIS = 4;
    /** The card's switches, for toggleBox. */
    public static final int TOGGLE_SHOWN = 0, TOGGLE_STICKY = 1, TOGGLE_SNAP = 2;
    // What a finger in the editor is holding on the card: a slider, or a tappable thing (ACT_*).
    private static final int PANEL_NONE = 0, PANEL_SIZE = 1, PANEL_OPACITY = 2;
    private static final int ACT_NONE = 0, ACT_DONE = 1, ACT_CANCEL = 2, ACT_RESET_THIS = 3, ACT_RESET_ALL = 4,
            ACT_CLOSE = 5, ACT_ADD_COMBO = 6, ACT_COMBO_CHANGE = 7, ACT_COMBO_DELETE = 8, ACT_CONFIRM_OK = 9,
            ACT_CONFIRM_CANCEL = 10, ACT_PICKER_CANCEL = 11, ACT_PICKER_CREATE = 12, ACT_OPACITY_GLOBAL = 13,
            ACT_STEP_SIZE_DOWN = 14, ACT_STEP_SIZE_UP = 15, ACT_STEP_OPACITY_DOWN = 16, ACT_STEP_OPACITY_UP = 17,
            ACT_SLIDER_SIZE = 18, ACT_SLIDER_OPACITY = 19,
            ACT_TOGGLE = 20, ACT_CHIP = 30;  // + TOGGLE_* / + the chip's place in kPickerMembers
    // The confirmation over the card, if any.
    private static final int CONFIRM_NONE = 0, CONFIRM_RESET_ALL = 1, CONFIRM_DISCARD = 2, CONFIRM_DELETE_COMBO = 3;
    private static final float kSnapGrid = 0.05f;

    private boolean editing;
    private boolean indonesian;  // the player's language (TouchOverlay keeps it in step): the editor's words follow it
    private java.util.ArrayList<Control> editStart;  // every control as editing began (CANCEL puts it back, combos too)
    private String editStartText;  // the layout then, to know whether Cancel would throw anything away
    private int selected = -1;   // the control the card edits (an index), or -1 for the teaching card
    private boolean everSelected;  // the invitation rings stop once the player has picked something
    private float cardX, cardY;  // the selected control's card, decided on select / drop (never mid-drag)
    private boolean picker;      // the combo picker is over the card
    private int pickerFor = -1;  // the combo being changed (its id), or -1 while a new one is being made
    private final boolean[] pickerPicked = new boolean[kPickerMembers.length];
    private int confirm = CONFIRM_NONE;
    private String notice;       // a short word after Reset this, gone in two seconds
    private long noticeUntil;
    private float cardAlpha = 1f, cardAlphaFrom = 1f, alphaOverride = -1f;  // the confirmation never fades
    private long cardFadeAt;
    // Each finger in the editor: the card thing it went down on, the control it drags (pointerControl), the card
    // slider it holds, whether it has really dragged yet, and where it is now.
    private final int[] pointerAction = new int[16], pointerPanel = new int[16];
    private final boolean[] pointerDragged = new boolean[16];
    private final float[] editX = new float[16], editY = new float[16];
    private final float[] dragX0 = new float[16], dragY0 = new float[16], dragOffX0 = new float[16], dragOffY0 = new float[16];
    // The size slider's and the pinch's offsets when the gesture began: each step lays out from them, so a control
    // held on the screen while it is big goes back to its place when it shrinks in the same gesture (S114 review).
    private float[] grabOff;
    private int panelIndex = -1;  // the control a card slider grabbed (another finger may select another meanwhile)
    // A pinch: the control (an index), its two fingers, their spread and the control's size when it began.
    private int pinchIndex = -1, pinchPtrA = -1, pinchPtrB = -1;
    private float pinchSpread0, pinchK0;

    /** The player's language for the editor's words (English until set). */
    public void setIndonesian(boolean indonesian) { this.indonesian = indonesian; }
    /** True while the editor's words are Indonesian, for the checks. */
    public boolean indonesian() { return indonesian; }
    private String t(String en, String id) { return indonesian ? id : en; }
    /** Buttons, triggers and combos can be sticky; the sticks and the d-pad cannot. */
    private static boolean buttonLike(int id) { return id >= COMBO1 || (id != LSTICK && id != RSTICK && id != DPAD); }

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
    /** True while a control holds on a tap (S146; buttons, triggers and combos). */
    public boolean controlSticky(int id) { Control c = find(id); return c != null && c.sticky; }
    public void setControlSticky(int id, boolean sticky) {
        Control c = find(id);
        if (c != null && buttonLike(id)) c.sticky = sticky;
    }
    /** True while a control's centre snaps to the grid as it is dragged in the editor (S146). */
    public boolean controlSnap(int id) { Control c = find(id); return c != null && c.snap; }
    public void setControlSnap(int id, boolean snap) { Control c = find(id); if (c != null) c.snap = snap; }
    /** The selected control's id, or -1 while the teaching card shows. */
    public int selectedControl() { return selected < 0 ? -1 : controls.get(selected).id; }

    public boolean editing() { return editing; }
    /** True while the combo picker is open, for the checks. */
    public boolean pickerOpen() { return picker; }
    /** True while a confirmation is over the card, for the checks. */
    public boolean confirmOpen() { return confirm != CONFIRM_NONE; }
    /** True when the editor holds changes Cancel would throw away. */
    public boolean editorDirty() { return editing && editStartText != null && !layoutText().equals(editStartText); }
    /** True while the card is still fading or a notice is up, so the view knows to draw again in a moment. */
    public boolean cardAnimating() {
        return editing && (Math.abs(cardAlphaNow() - cardAlphaTarget()) > 0.01f
                || (notice != null && System.currentTimeMillis() < noticeUntil));
    }
    /** True when any control is away from its default place, size, opacity, shown, sticky or snap, or a combo
     * exists at all (S159: a combo on its own is a layout worth saving). */
    public boolean moved() {
        for (Control c : controls)
            if (c.isCombo() || c.offX != 0 || c.offY != 0 || c.k != 1f || c.alpha >= 0 || !c.shown || c.sticky || c.snap)
                return true;
        return false;
    }
    /** The editor: the pad lets go of everything (nothing reaches the game while editing). */
    public void startEdit() {
        cancel();
        editing = true;
        editStart = new java.util.ArrayList<>();
        for (Control c : controls) editStart.add(new Control(c));
        editStartText = layoutText();
        java.util.Arrays.fill(pointerAction, ACT_NONE);
        java.util.Arrays.fill(pointerPanel, PANEL_NONE);
        java.util.Arrays.fill(pointerDragged, false);
        selected = -1;
        everSelected = false;
        picker = false;
        pickerFor = -1;
        confirm = CONFIRM_NONE;
        notice = null;
        pinchIndex = -1;
        cardAlpha = cardAlphaFrom = 1f;
        decideCard();
    }
    /** Leaves the editor: keep = the new layout stays (DONE), else the one from before editing (CANCEL), combos
     * made or deleted in between included. */
    public void endEdit(boolean keep) {
        if (!keep && editStart != null) {
            controls.clear();
            for (Control c : editStart) controls.add(new Control(c));
            place();
        }
        editing = false;
        selected = -1;
        picker = false;
        confirm = CONFIRM_NONE;
        notice = null;
        pinchIndex = -1;
        java.util.Arrays.fill(pointerControl, -1);
        java.util.Arrays.fill(pointerAction, ACT_NONE);
        java.util.Arrays.fill(pointerPanel, PANEL_NONE);
        java.util.Arrays.fill(pointerDragged, false);
    }
    /** Back / Cancel from outside the card: true when the editor took it (a confirmation opened or closed, or the
     * picker closed) and stays open; false when there is nothing to lose and the caller should end the editor. */
    public boolean requestCancel() {
        if (!editing) return false;
        if (confirm != CONFIRM_NONE) { confirm = CONFIRM_NONE; return true; }
        if (picker) { picker = false; pickerFor = -1; return true; }
        if (editorDirty()) { confirm = CONFIRM_DISCARD; return true; }
        return false;
    }
    /** Every control back to its default place and settings, combos deleted. */
    public void resetLayout() {
        int combos = comboCount();
        if (combos > 0) editorEvents.add("combos deleted by reset all: " + combos + ", combos now 0");
        controls.removeIf(Control::isCombo);
        for (Control c : controls) resetControl(c);
        selected = -1;
        place();
        decideCard();
    }
    /** One control back to its default place and settings (RESET THIS); a combo keeps its members and its home. */
    public void resetOne(int id) {
        Control c = find(id);
        if (c == null) return;
        resetControl(c);
        place();
        decideCard();
    }
    private void resetControl(Control c) {
        c.offX = 0; c.offY = 0; c.k = 1f; c.alpha = -1f; c.shown = true; c.sticky = false; c.snap = false; c.latched = false;
    }

    // ---- the card's geometry (S159). Everything is in units, so the card keeps its shape on any screen; on the
    // player's 2400x1080 the selected card is about 760x790, clear of the stick and d-pad rims it sits between.

    private float cardW() { return Math.min(0.72f * unit, width - 0.06f * unit); }
    private float cardH() {
        boolean combo = selected >= 0 && controls.get(selected).isCombo();
        return Math.min((combo ? 0.82f : 0.73f) * unit, height - 0.04f * unit);
    }
    private float pickerW() { return Math.min(0.90f * unit, width - 0.06f * unit); }
    private float pickerH() { return Math.min(0.74f * unit, height - 0.04f * unit); }
    private float[] centred(float w, float h) {
        return new float[] {(width - w) / 2, (height - h) / 2, (width + w) / 2, (height + h) / 2};
    }
    /** The editor card on the screen now {left, top, right, bottom} - teaching, selected control, or combo picker -
     * or null while not editing. */
    public float[] cardBox() {
        if (!editing || unit <= 0) return null;
        if (picker) return centred(pickerW(), pickerH());
        return new float[] {cardX, cardY, cardX + cardW(), cardY + cardH()};
    }
    /** The selected control's card, or null while nothing is selected (the teaching card is cardBox). */
    public float[] panelBox() { return selected < 0 || picker ? null : cardBox(); }
    // The card sits in the middle unless that would cover the selected control (dragged there by hand): then the
    // spot that covers it least, buries no other control's centre, and overlaps the rest least - the middle
    // shifted up or down, or a side spot. The teaching card likewise steps aside for a combo parked in the
    // middle, or it could never be picked up again. Decided when the selection changes and when a drag ends,
    // never mid-drag - while dragging the card fades and lets touches through instead.
    private void decideCard() {
        if (unit <= 0) return;
        // Not while a slider is held: the track must not slide out from under the finger when another finger
        // selects a control the middle card would cover. editUp decides again when the slider is let go.
        for (int held : pointerPanel) if (held != PANEL_NONE) return;
        float w = cardW(), h = cardH();
        float midX = (width - w) / 2, midY = Math.max(0.02f * unit, (height - h) / 2);
        float upY = Math.max(0.02f * unit, midY - 0.16f * unit);
        float downY = Math.min(height - h - 0.02f * unit, midY + 0.16f * unit);
        float[][] spots = {{midX, midY}, {midX, upY}, {midX, downY},
                {0.037f * unit, midY}, {width - w - 0.037f * unit, midY}};
        float bestCover = Float.MAX_VALUE, bestCentres = Float.MAX_VALUE, bestOverlap = Float.MAX_VALUE;
        cardX = midX;
        cardY = midY;
        for (float[] spot : spots) {
            float cover = 0, centres = 0, overlap = 0;
            for (int i = 0; i < controls.size(); i++) {
                Control c = controls.get(i);
                float[] b = boxOf(c);
                float ox = Math.min(spot[0] + w, b[2]) - Math.max(spot[0], b[0]);
                float oy = Math.min(spot[1] + h, b[3]) - Math.max(spot[1], b[1]);
                boolean mustSee = i == selected || (selected < 0 && c.isCombo());
                if (ox > 0 && oy > 0) {
                    overlap += ox * oy / (unit * unit) * (mustSee ? 4f : 1f);
                    // Covering more than a rim of the control being edited (or of a combo, on the teaching
                    // card) is what a spot is judged on first; a rim under the card is still tappable.
                    if (mustSee && ox * oy > 0.10f * (b[2] - b[0]) * (b[3] - b[1])) cover += ox * oy;
                }
                if (!mustSee && c.cx >= spot[0] && c.cx <= spot[0] + w && c.cy >= spot[1] && c.cy <= spot[1] + h)
                    centres++;
            }
            if (cover < bestCover - 1f || (cover <= bestCover + 1f && (centres < bestCentres
                    || (centres == bestCentres && overlap < bestOverlap - 1e-6f)))) {
                bestCover = cover;
                bestCentres = centres;
                bestOverlap = overlap;
                cardX = spot[0];
                cardY = spot[1];
            }
        }
    }
    private void select(int index) {
        if (selected != index) {
            selected = index;
            if (index >= 0) everSelected = true;
            decideCard();
        }
    }
    private boolean inRect(float[] r, float x, float y) {
        return r != null && x >= r[0] && x <= r[2] && y >= r[1] && y <= r[3];
    }
    private float[] rect(float l, float t, float r, float b) { return new float[] {l, t, r, b}; }

    // The card's inside: a margin, then rows. The footer buttons sit at the bottom, under the thumbs.
    private float pad() { return 0.037f * unit; }
    private float[] footerBox(float[] card, int which) {  // 0 left, 1 middle (flexible), 2 right
        float h = 0.081f * unit, top = card[3] - pad() - h, gap = 0.012f * unit;
        float leftW = 0.155f * unit, rightW = 0.19f * unit;
        float l = card[0] + pad(), r = card[2] - pad();
        if (which == 0) return rect(l, top, l + leftW, top + h);
        if (which == 2) return rect(r - rightW, top, r, top + h);
        return rect(l + leftW + gap, top, r - rightW - gap, top + h);
    }
    private float[] closeBox(float[] card) {
        float s = 0.068f * unit;
        return rect(card[2] - pad() - s, card[1] + 0.02f * unit, card[2] - pad(), card[1] + 0.02f * unit + s);
    }
    private boolean selectedIsCombo() { return selected >= 0 && controls.get(selected).isCombo(); }
    private float sliderLabelY(float[] card, boolean size) {
        float base = card[1] + (selectedIsCombo() ? 0.235f : 0.155f) * unit;
        return size ? base : base + 0.12f * unit;
    }
    /** A card slider's track {left, centreY, right}: the size slider or the opacity one. */
    public float[] sizeTrack() { return sliderTrack(true); }
    public float[] opacityTrack() { return sliderTrack(false); }
    private float[] sliderTrack(boolean size) {
        float[] card = panelBox();
        if (card == null) return null;
        float cy = sliderLabelY(card, size) + 0.055f * unit;
        return new float[] {card[0] + pad() + 0.078f * unit, cy, card[2] - pad() - 0.078f * unit};
    }
    private float[] stepperBox(float[] card, boolean size, boolean up) {
        float cy = sliderLabelY(card, size) + 0.055f * unit, s = 0.075f * unit;
        float cx = up ? card[2] - pad() - 0.031f * unit : card[0] + pad() + 0.031f * unit;
        return rect(cx - s / 2, cy - s / 2, cx + s / 2, cy + s / 2);
    }
    private float[] opacityValueBox(float[] card) {
        float cy = sliderLabelY(card, false);
        return rect(card[2] - pad() - 0.24f * unit, cy - 0.032f * unit, card[2] - pad(), cy + 0.032f * unit);
    }
    private float[] toggleRowBox(float[] card, int which) {
        float top = card[1] + (selectedIsCombo() ? 0.475f : 0.395f) * unit + which * 0.072f * unit;
        return rect(card[0] + pad(), top, card[2] - pad(), top + 0.066f * unit);
    }
    /** A switch row's whole tap area {left, top, right, bottom} (TOGGLE_*), or null when it is not offered
     * (Sticky on a stick or the d-pad: the row still draws, dimmed, with its reason). */
    public float[] toggleBox(int which) {
        float[] card = panelBox();
        if (card == null) return null;
        if (which == TOGGLE_STICKY && !buttonLike(controls.get(selected).id)) return null;
        return toggleRowBox(card, which);
    }
    private float[] comboRowBox(float[] card) {
        float top = card[1] + 0.132f * unit;
        return rect(card[0] + pad(), top, card[2] - pad(), top + 0.068f * unit);
    }
    private float[] comboRowButton(float[] card, boolean delete) {
        float[] row = comboRowBox(card);
        float w = 0.125f * unit, gap = 0.01f * unit, h = 0.052f * unit, cy = (row[1] + row[3]) / 2;
        float r = delete ? row[2] - 0.01f * unit : row[2] - 0.01f * unit - w - gap;
        return rect(r - w, cy - h / 2, r, cy + h / 2);
    }
    // The teaching card's two middle buttons: Add combo (left) and Reset all (right).
    private float[] teachingButton(float[] card, boolean addCombo) {
        float top = card[1] + 0.475f * unit, h = 0.075f * unit, gap = 0.014f * unit;
        float l = card[0] + pad(), r = card[2] - pad(), mid = (l + r) / 2;
        return addCombo ? rect(l, top, mid - gap / 2, top + h) : rect(mid + gap / 2, top, r, top + h);
    }
    private float[] chipBox(float[] card, int chip) {
        float gap = 0.012f * unit, l = card[0] + pad(), innerW = card[2] - card[0] - 2 * pad();
        float w = (innerW - 3 * gap) / 4, h = 0.068f * unit;
        float x = l + (chip % 4) * (w + gap), y = card[1] + 0.14f * unit + (chip / 4) * (h + 0.011f * unit);
        return rect(x, y, x + w, y + h);
    }
    /** A combo picker chip's box, for the checks; null while the picker is closed. */
    public float[] chipBox(int chip) {
        if (!picker || chip < 0 || chip >= kPickerMembers.length) return null;
        return chipBox(cardBox(), chip);
    }
    private float[] confirmBox() {
        return centred(Math.min(0.66f * unit, width - 0.08f * unit), Math.min(0.36f * unit, height - 0.06f * unit));
    }
    private float[] confirmButton(boolean ok) {
        float[] box = confirmBox();
        float h = 0.081f * unit, top = box[3] - pad() - h;
        if (ok) return rect(box[2] - pad() - 0.22f * unit, top, box[2] - pad(), top + h);
        return rect(box[0] + pad(), top, box[0] + pad() + 0.18f * unit, top + h);
    }
    /** An editor action's box on the screen now {left, top, right, bottom}, for the checks: Done / Cancel on the
     * card's footer (Cancel is the confirming button while the discard question is up), Reset this while a control
     * is selected, Reset all on the teaching card (its confirming button while that question is up). An action
     * that is not offered is an empty box. */
    public float[] editButtonBox(int k) {
        if (!editing || unit <= 0) return rect(0, 0, 0, 0);
        if (confirm == CONFIRM_DISCARD && k == EDIT_CANCEL) return confirmButton(true);
        if (confirm == CONFIRM_RESET_ALL && k == EDIT_RESET_ALL) return confirmButton(true);
        if (confirm != CONFIRM_NONE) return rect(0, 0, 0, 0);
        float[] card = cardBox();
        switch (k) {
            case EDIT_DONE: return picker ? rect(0, 0, 0, 0) : footerBox(card, 2);
            case EDIT_CANCEL: return footerBox(card, 0);
            case EDIT_RESET_THIS: return selected >= 0 && !picker ? footerBox(card, 1) : rect(0, 0, 0, 0);
            case EDIT_RESET_ALL: return selected < 0 && !picker ? teachingButton(card, false) : rect(0, 0, 0, 0);
            default: return rect(0, 0, 0, 0);
        }
    }
    /** The teaching card's Add combo button, or null while it is not offered (a control selected, the picker
     * open, or four combos already made), for the checks. */
    public float[] addComboBox() {
        if (!editing || picker || selected >= 0 || comboCount() >= kMaxCombos) return null;
        return teachingButton(cardBox(), true);
    }
    /** The combo picker's Create / Save button, or null while the picker is closed, for the checks. */
    public float[] comboPickerCreateBox() { return picker ? footerBox(cardBox(), 2) : null; }
    /** The selected combo's Change (delete = false) or Delete button, or null, for the checks. */
    public float[] selectedComboButtonBox(boolean delete) {
        return selectedIsCombo() && !picker ? comboRowButton(cardBox(), delete) : null;
    }
    /** An action button's centre in pixels, for the PC preview's checks. */
    public float[] editButtonCentre(int k) { float[] b = editButtonBox(k); return new float[] {(b[0] + b[2]) / 2, (b[1] + b[3]) / 2}; }

    // The card fades while a control is dragged or pinched, and lets touches through from the moment the drag is
    // real (the fade itself is only looks, 120 ms).
    private boolean cardFaded() {
        if (pinchIndex >= 0) return true;
        for (int p = 0; p < pointerControl.length; p++)
            if (pointerControl[p] >= 0 && pointerDragged[p]) return true;
        return false;
    }
    private float cardAlphaTarget() { return cardFaded() ? 0.18f : 1f; }
    private float cardAlphaNow() {
        float target = cardAlphaTarget();
        if (target != cardAlpha) {
            cardAlphaFrom = cardAlpha;
            cardAlpha = target;
            cardFadeAt = System.currentTimeMillis();
        }
        float f = Math.min(1f, (System.currentTimeMillis() - cardFadeAt) / 120f);
        return cardAlphaFrom + (cardAlpha - cardAlphaFrom) * f;
    }
    private int ca(int argb) {  // a card colour at the card's current fade
        int alpha8 = Math.round(((argb >>> 24) & 0xFF) * (alphaOverride >= 0 ? alphaOverride : cardAlphaNow()));
        return (alpha8 << 24) | (argb & 0xFFFFFF);
    }

    private int indexOf(int id) {
        for (int i = 0; i < controls.size(); i++) if (controls.get(i).id == id) return i;
        return -1;
    }
    private void grabOffsets() {
        grabOff = new float[controls.size() * 2];
        for (int i = 0; i < controls.size(); i++) {
            grabOff[2 * i] = controls.get(i).offX;
            grabOff[2 * i + 1] = controls.get(i).offY;
        }
    }
    // The grabbed control back at the offset the gesture began with, then the new size (see grabOff).
    private void sizeFromGesture(Control c, float k) {
        if (grabOff != null) {
            int i = indexOf(c.id);
            if (i >= 0 && 2 * i + 1 < grabOff.length) { c.offX = grabOff[2 * i]; c.offY = grabOff[2 * i + 1]; }
        }
        setControlSize(c.id, k);
    }
    private void applyPanelSlider(int which, float x) {
        Control c = controls.get(panelIndex >= 0 ? panelIndex : selected);
        float[] track = which == PANEL_SIZE ? sizeTrack() : opacityTrack();
        if (track == null) return;
        float t = track[2] > track[0] ? Math.max(0f, Math.min(1f, (x - track[0]) / (track[2] - track[0]))) : 0.5f;
        if (which == PANEL_SIZE) sizeFromGesture(c, TouchSizeSlider.kFromT(t));
        else c.alpha = 0.05f + 0.95f * t;
    }
    private void stepValue(boolean size, boolean up) {
        Control c = controls.get(selected);
        if (size) {
            int percent = Math.round(c.k * 100) + (up ? 5 : -5);
            grabOffsets();
            sizeFromGesture(c, Math.max(50, Math.min(200, percent)) / 100f);
        } else {
            float alpha = c.alpha >= 0 ? c.alpha : globalAlpha;
            int percent = Math.round(alpha * 100) + (up ? 5 : -5);
            c.alpha = Math.max(5, Math.min(100, percent)) / 100f;
        }
    }

    private int pickerCount() {
        int n = 0;
        for (boolean b : pickerPicked) if (b) n++;
        return n;
    }
    private int[] pickerMembers() {
        int[] out = new int[pickerCount()];
        int j = 0;
        for (int i = 0; i < kPickerMembers.length; i++) if (pickerPicked[i]) out[j++] = kPickerMembers[i];
        return out;
    }
    private boolean sameMembers(int[] a, int[] b) {
        if (a.length != b.length) return false;
        for (int m : a) {
            boolean found = false;
            for (int n : b) found |= m == n;
            if (!found) return false;
        }
        return true;
    }
    private boolean pickerDuplicate() {
        int[] members = pickerMembers();
        for (Control c : controls)
            if (c.isCombo() && c.id != pickerFor && sameMembers(c.members, members)) return true;
        return false;
    }
    private boolean pickerCanCreate() {
        return pickerCount() >= 2 && !pickerDuplicate() && (pickerFor >= 0 || comboCount() < kMaxCombos);
    }
    private void openPicker(int forId) {
        picker = true;
        pickerFor = forId;
        java.util.Arrays.fill(pickerPicked, false);
        Control c = forId >= 0 ? find(forId) : null;
        if (c != null)
            for (int m : c.members)
                for (int i = 0; i < kPickerMembers.length; i++)
                    if (kPickerMembers[i] == m) pickerPicked[i] = true;
    }
    // A new combo appears in the first roomy spot (right, left, bottom, top), already selected so it can be
    // dragged straight to where the player wants it.
    private void createCombo(int[] members) {
        int id = COMBO1;
        while (find(id) != null) id++;
        Control c = new Control(id, "", 0);
        c.setMembers(members);
        float[][] spots = {{width - 0.34f * unit, height * 0.40f}, {0.34f * unit, height * 0.40f},
                {width - 0.36f * unit, height * 0.84f}, {0.36f * unit, height * 0.84f},
                {width / 2, height - 0.16f * unit}, {width / 2, 0.16f * unit}};
        float hw = comboHalfWidth(c) * scale * unit, r = 0.052f * scale * unit;
        float bestX = spots[0][0], bestY = spots[0][1], bestScore = Float.MAX_VALUE;
        // The card that opens on the new combo sits in the middle; a spot under it would push the card aside
        // over the edge controls, so it counts heavily against a spot.
        float cardL = (width - cardW()) / 2, cardT = Math.max(0.02f * unit, (height - 0.82f * unit) / 2);
        for (float[] s : spots) {
            float score = 0;
            for (Control o : controls) {
                float[] b = boxOf(o);
                float ox = Math.min(s[0] + hw, b[2]) - Math.max(s[0] - hw, b[0]);
                float oy = Math.min(s[1] + r, b[3]) - Math.max(s[1] - r, b[1]);
                if (ox > 0 && oy > 0) score += ox * oy;
            }
            float cox = Math.min(s[0] + hw, cardL + cardW()) - Math.max(s[0] - hw, cardL);
            float coy = Math.min(s[1] + r, cardT + 0.82f * unit) - Math.max(s[1] - r, cardT);
            if (cox > 0 && coy > 0) score += 4f * cox * coy;
            if (score < bestScore) { bestScore = score; bestX = s[0]; bestY = s[1]; }
            if (score == 0) break;
        }
        c.homeX = bestX / unit;
        c.homeY = bestY / unit;
        controls.add(c);
        editorEvents.add("combo created " + c.name() + " members=" + comboLabel(members)
                + " combos=" + comboCount());
        place();
        select(controls.size() - 1);
    }
    private void deleteSelectedCombo() {
        if (selected < 0 || !controls.get(selected).isCombo()) return;
        Control gone = controls.get(selected);
        String line = "combo deleted " + gone.name() + " members=" + comboLabel(gone.members);
        controls.remove(selected);
        editorEvents.add(line + " combos=" + comboCount());
        selected = -1;
        place();
        decideCard();
    }

    private boolean anotherPointerBusy(int pointer) {
        for (int p = 0; p < pointerControl.length; p++) {
            if (p == pointer) continue;
            if (pointerPanel[p] != PANEL_NONE || pointerControl[p] >= 0) return true;
        }
        return false;
    }
    /** A finger went down in the editor (true = redraw). */
    public boolean editDown(int pointer, float x, float y) {
        if (!editing || pointer < 0 || pointer >= pointerControl.length) return false;
        editX[pointer] = x; editY[pointer] = y;
        pointerAction[pointer] = ACT_NONE;
        pointerPanel[pointer] = PANEL_NONE;
        pointerDragged[pointer] = false;
        // A confirmation is modal: its two buttons, nothing else.
        if (confirm != CONFIRM_NONE) {
            pointerControl[pointer] = -1;
            if (inRect(confirmButton(true), x, y)) pointerAction[pointer] = ACT_CONFIRM_OK;
            else if (inRect(confirmButton(false), x, y)) pointerAction[pointer] = ACT_CONFIRM_CANCEL;
            return true;
        }
        float[] card = cardBox();
        // While a control is dragged or pinched the card is faded and out of the touch path; another finger then
        // only joins the pinch, it does not tap through onto the card or empty ground.
        boolean cardLive = !cardFaded();
        boolean insideCard = cardLive && inRect(card, x, y);
        if (insideCard) {
            int action = anotherPointerBusy(pointer) ? ACT_NONE : cardActionAt(card, x, y);
            if (action == ACT_SLIDER_SIZE || action == ACT_SLIDER_OPACITY) {
                pointerControl[pointer] = -1;
                pointerPanel[pointer] = action == ACT_SLIDER_SIZE ? PANEL_SIZE : PANEL_OPACITY;
                panelIndex = selected;
                grabOffsets();
                applyPanelSlider(pointerPanel[pointer], x);
                return true;
            }
            if (action != ACT_NONE || picker) {
                pointerControl[pointer] = -1;
                pointerAction[pointer] = action;
                return true;
            }
            // The card's empty ground over a control (a stick rim, a combo parked in the middle): the tap is
            // the control's, so nothing the card happens to cover is out of reach. With no control under it,
            // the card keeps the tap (below) instead of deselecting.
        }
        if (picker) {  // the picker is modal too: outside its card is nothing
            pointerControl[pointer] = -1;
            return true;
        }
        int best = nearestControl(x, y, 1f);
        if (best < 0 && cardLive) best = nearestControl(x, y, 1.15f);
        if (cardFaded() && pinchIndex < 0) {
            // Mid-drag: only a second finger on the dragged control (the pinch) counts.
            boolean onDragged = false;
            for (int p = 0; p < pointerControl.length; p++)
                onDragged |= p != pointer && pointerControl[p] >= 0 && pointerControl[p] == best;
            if (!onDragged) { pointerControl[pointer] = -1; return true; }
        }
        pointerControl[pointer] = best;
        if (best < 0) {
            if (insideCard) return true;
            boolean hid = selected >= 0;
            if (hid) select(-1);
            return hid;
        }
        select(best);
        dragX0[pointer] = x; dragY0[pointer] = y;
        dragOffX0[pointer] = controls.get(best).offX; dragOffY0[pointer] = controls.get(best).offY;
        // A second finger on the same control starts a pinch.
        if (pinchIndex < 0) {
            for (int q = 0; q < pointerControl.length; q++) {
                if (q != pointer && pointerControl[q] == best && pointerPanel[q] == PANEL_NONE) {
                    pinchIndex = best;
                    pinchPtrA = q;
                    pinchPtrB = pointer;
                    pinchSpread0 = Math.max(0.02f * unit, spread(q, pointer));
                    pinchK0 = controls.get(best).k;
                    grabOffsets();
                    pointerAction[q] = ACT_NONE;
                    select(best);
                    break;
                }
            }
        }
        return true;
    }
    // What a finger on the card holds: a slider (ACT_SLIDER_*), a tappable thing (ACT_*), or the card's own ground.
    private int cardActionAt(float[] card, float x, float y) {
        if (picker) {
            for (int i = 0; i < kPickerMembers.length; i++)
                if (inRect(chipBox(card, i), x, y)) return ACT_CHIP + i;
            if (inRect(closeBox(card), x, y)) return ACT_PICKER_CANCEL;
            if (inRect(footerBox(card, 0), x, y)) return ACT_PICKER_CANCEL;
            if (inRect(footerBox(card, 2), x, y) && pickerCanCreate()) return ACT_PICKER_CREATE;
            return ACT_NONE;
        }
        if (selected < 0) {
            if (inRect(teachingButton(card, true), x, y) && comboCount() < kMaxCombos) return ACT_ADD_COMBO;
            if (inRect(teachingButton(card, false), x, y)) return ACT_RESET_ALL;
            if (inRect(footerBox(card, 0), x, y)) return ACT_CANCEL;
            if (inRect(footerBox(card, 2), x, y)) return ACT_DONE;
            return ACT_NONE;
        }
        float[] s = sizeTrack(), o = opacityTrack();
        if (inRect(stepperBox(card, true, false), x, y)) return ACT_STEP_SIZE_DOWN;
        if (inRect(stepperBox(card, true, true), x, y)) return ACT_STEP_SIZE_UP;
        if (inRect(stepperBox(card, false, false), x, y)) return ACT_STEP_OPACITY_DOWN;
        if (inRect(stepperBox(card, false, true), x, y)) return ACT_STEP_OPACITY_UP;
        if (Math.abs(y - s[1]) <= 0.04f * unit && x >= s[0] - 0.02f * unit && x <= s[2] + 0.02f * unit) return ACT_SLIDER_SIZE;
        if (Math.abs(y - o[1]) <= 0.04f * unit && x >= o[0] - 0.02f * unit && x <= o[2] + 0.02f * unit) return ACT_SLIDER_OPACITY;
        if (inRect(opacityValueBox(card), x, y) && controls.get(selected).alpha >= 0) return ACT_OPACITY_GLOBAL;
        for (int i = TOGGLE_SHOWN; i <= TOGGLE_SNAP; i++)
            if (toggleBox(i) != null && inRect(toggleRowBox(card, i), x, y)) return ACT_TOGGLE + i;
        if (selectedIsCombo()) {
            if (inRect(comboRowButton(card, false), x, y)) return ACT_COMBO_CHANGE;
            if (inRect(comboRowButton(card, true), x, y)) return ACT_COMBO_DELETE;
        }
        if (inRect(closeBox(card), x, y)) return ACT_CLOSE;
        if (inRect(footerBox(card, 0), x, y)) return ACT_CANCEL;
        if (inRect(footerBox(card, 1), x, y)) return ACT_RESET_THIS;
        if (inRect(footerBox(card, 2), x, y)) return ACT_DONE;
        return ACT_NONE;
    }
    private float spread(int a, int b) {
        float dx = editX[a] - editX[b], dy = editY[a] - editY[b];
        return (float) Math.sqrt(dx * dx + dy * dy);
    }
    private int nearestControl(float x, float y, float slack) {
        int best = -1;
        float bestD = Float.MAX_VALUE;
        for (int i = 0; i < controls.size(); i++) {
            Control c = controls.get(i);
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
            sizeFromGesture(controls.get(pinchIndex), pinchK0 * spread(pinchPtrA, pinchPtrB) / pinchSpread0);
            return true;
        }
        if (pointerControl[pointer] < 0 || unit <= 0) return false;
        Control dragged = controls.get(pointerControl[pointer]);
        float mx = x - dragX0[pointer], my = y - dragY0[pointer];
        if (!pointerDragged[pointer]) {
            float still = 0.012f * unit;
            if (mx * mx + my * my < still * still) return false;
            pointerDragged[pointer] = true;  // the card fades and lets go from here
        }
        dragged.offX = dragOffX0[pointer] + mx / unit;
        dragged.offY = dragOffY0[pointer] + my / unit;
        place();
        if (dragged.snap) {  // S146: the centre on the grid
            float grid = kSnapGrid * unit;
            dragged.offX += (Math.round(dragged.cx / grid) * grid - dragged.cx) / unit;
            dragged.offY += (Math.round(dragged.cy / grid) * grid - dragged.cy) / unit;
            place();
        }
        return true;
    }
    /** A finger went up in the editor: what the tap did (EDIT_*), else EDIT_NONE. A tap counts only when the
     * finger went down and up on the same thing, so sliding off a row or button takes it back. */
    public int editUp(int pointer, float x, float y) {
        if (!editing || pointer < 0 || pointer >= pointerControl.length) return EDIT_NONE;
        editX[pointer] = x; editY[pointer] = y;
        int action = pointerAction[pointer];
        boolean wasSlider = pointerPanel[pointer] != PANEL_NONE;
        boolean wasDrag = pointerControl[pointer] >= 0 && pointerDragged[pointer];
        if (pinchIndex >= 0 && (pointer == pinchPtrA || pointer == pinchPtrB)) {
            // The pinch ends; the finger that stays drags from where it is, so the control does not jump.
            int other = pointer == pinchPtrA ? pinchPtrB : pinchPtrA;
            Control c = controls.get(pinchIndex);
            dragX0[other] = editX[other]; dragY0[other] = editY[other];
            dragOffX0[other] = c.offX; dragOffY0[other] = c.offY;
            pointerDragged[other] = true;
            pinchIndex = -1;
            wasDrag = true;
        }
        pointerAction[pointer] = ACT_NONE;
        pointerPanel[pointer] = PANEL_NONE;
        pointerControl[pointer] = -1;
        pointerDragged[pointer] = false;
        if (action != ACT_NONE && actionStillUnder(action, x, y)) return doAction(action);
        if ((wasDrag && pinchIndex < 0) || wasSlider) decideCard();
        return EDIT_NONE;
    }
    private boolean actionStillUnder(int action, float x, float y) {
        if (action == ACT_CONFIRM_OK) return inRect(confirmButton(true), x, y);
        if (action == ACT_CONFIRM_CANCEL) return inRect(confirmButton(false), x, y);
        float[] card = cardBox();
        return card != null && inRect(card, x, y) && cardActionAt(card, x, y) == action;
    }
    private int doAction(int action) {
        switch (action) {
            case ACT_DONE:
                return EDIT_DONE;
            case ACT_CANCEL:
                if (editorDirty()) { confirm = CONFIRM_DISCARD; return EDIT_NONE; }
                return EDIT_CANCEL;
            case ACT_RESET_ALL:
                confirm = CONFIRM_RESET_ALL;
                return EDIT_NONE;
            case ACT_RESET_THIS: {
                Control c = controls.get(selected);
                resetOne(c.id);
                notice = t(titleName(c) + " was reset", titleName(c) + " diatur ulang");
                noticeUntil = System.currentTimeMillis() + 2000;
                return EDIT_RESET_THIS;
            }
            case ACT_CLOSE:
                select(-1);
                return EDIT_NONE;
            case ACT_ADD_COMBO:
                openPicker(-1);
                return EDIT_NONE;
            case ACT_COMBO_CHANGE:
                openPicker(controls.get(selected).id);
                return EDIT_NONE;
            case ACT_COMBO_DELETE:
                confirm = CONFIRM_DELETE_COMBO;
                return EDIT_NONE;
            case ACT_CONFIRM_CANCEL:
                confirm = CONFIRM_NONE;
                return EDIT_NONE;
            case ACT_CONFIRM_OK: {
                int what = confirm;
                confirm = CONFIRM_NONE;
                if (what == CONFIRM_RESET_ALL) { resetLayout(); return EDIT_RESET_ALL; }
                if (what == CONFIRM_DISCARD) return EDIT_CANCEL;
                if (what == CONFIRM_DELETE_COMBO) deleteSelectedCombo();
                return EDIT_NONE;
            }
            case ACT_PICKER_CANCEL:
                picker = false;
                pickerFor = -1;
                return EDIT_NONE;
            case ACT_PICKER_CREATE: {
                int[] members = pickerMembers();
                int forId = pickerFor;
                picker = false;
                pickerFor = -1;
                if (forId >= 0) {
                    Control c = find(forId);
                    if (c != null) {
                        String before = comboLabel(c.members);
                        c.setMembers(members);
                        editorEvents.add("combo changed " + c.name() + " members=" + before + " -> "
                                + comboLabel(members) + " combos=" + comboCount());
                        place();
                        select(indexOf(forId));
                    }
                } else {
                    createCombo(members);
                }
                return EDIT_NONE;
            }
            case ACT_OPACITY_GLOBAL:
                controls.get(selected).alpha = -1f;  // back to following the launcher's Opacity
                return EDIT_NONE;
            case ACT_STEP_SIZE_DOWN: stepValue(true, false); return EDIT_NONE;
            case ACT_STEP_SIZE_UP: stepValue(true, true); return EDIT_NONE;
            case ACT_STEP_OPACITY_DOWN: stepValue(false, false); return EDIT_NONE;
            case ACT_STEP_OPACITY_UP: stepValue(false, true); return EDIT_NONE;
            default:
                if (action >= ACT_CHIP) {
                    pickerPicked[action - ACT_CHIP] = !pickerPicked[action - ACT_CHIP];
                } else if (action >= ACT_TOGGLE) {
                    Control c = controls.get(selected);
                    int which = action - ACT_TOGGLE;
                    if (which == TOGGLE_SHOWN) c.shown = !c.shown;
                    else if (which == TOGGLE_STICKY) c.sticky = !c.sticky;
                    else c.snap = !c.snap;
                }
                return EDIT_NONE;
        }
    }

    /** The layout as text (the file touch_layout.txt): a first line, then "NAME dx dy" in units per moved control,
     * then the keyword lines (SIZE / ALPHA / HIDE / STICKY / SNAP) for the controls that differ from their
     * defaults, then one line per combo (S159): "COMBO COMBO1 cx cy k alpha flags LT,RT" - centre in units from
     * the left / top, alpha -1 for the launcher's Opacity, flags 1 shown + 2 sticky + 4 snap. Eight fields, so a
     * build from before the combos skips the line whole and keeps the rest of the layout. */
    public String layoutText() {
        StringBuilder sb = new StringBuilder("wwe2k14 touch layout 1\n");
        for (Control c : controls) {
            if (c.isCombo() || (c.offX == 0 && c.offY == 0)) continue;
            sb.append(c.name()).append(String.format(java.util.Locale.ROOT, " %.4f %.4f\n", c.offX, c.offY));
        }
        for (Control c : controls) {
            if (c.isCombo() || c.k == 1f) continue;
            sb.append("SIZE ").append(c.name()).append(String.format(java.util.Locale.ROOT, " %.4f\n", c.k));
        }
        for (Control c : controls) {
            if (c.isCombo() || c.alpha < 0) continue;
            sb.append("ALPHA ").append(c.name()).append(String.format(java.util.Locale.ROOT, " %.4f\n", c.alpha));
        }
        for (Control c : controls) if (!c.isCombo() && !c.shown) sb.append("HIDE ").append(c.name()).append(" 1\n");
        for (Control c : controls) if (!c.isCombo() && c.sticky) sb.append("STICKY ").append(c.name()).append(" 1\n");
        for (Control c : controls) if (!c.isCombo() && c.snap) sb.append("SNAP ").append(c.name()).append(" 1\n");
        for (Control c : controls) {
            if (!c.isCombo()) continue;
            float cx = unit > 0 ? c.cx / unit : c.homeX + c.offX;
            float cy = unit > 0 ? c.cy / unit : c.homeY + c.offY;
            int flags = (c.shown ? 1 : 0) | (c.sticky ? 2 : 0) | (c.snap ? 4 : 0);
            sb.append("COMBO ").append(c.name())
                    .append(String.format(java.util.Locale.ROOT, " %.4f %.4f %.4f %.4f %d ", cx, cy, c.k, c.alpha, flags));
            for (int i = 0; i < c.members.length; i++) {
                if (i > 0) sb.append(',');
                sb.append(memberSaveName(c.members[i]));
            }
            sb.append('\n');
        }
        return sb.toString();
    }
    /** Places the controls from layoutText's text (unknown names and broken lines are skipped; null = defaults). */
    public void setLayoutText(String text) {
        controls.removeIf(Control::isCombo);
        for (Control c : controls) { resetControl(c); c.latched = false; }
        if (text != null) {
            for (String line : text.split("\n")) {
                String[] f = line.trim().split("\\s+");
                if (f[0].equals("COMBO")) {  // S159: eight fields; anything else is not a combo line
                    if (f.length == 8) readCombo(f);
                    continue;
                }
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
    // A combo line of the saved layout (S159). Anything broken - an unknown or repeated member, fewer than two
    // members, a name taken or out of range, a number that is not one - skips the combo whole, like every other
    // broken line; the rest of the layout still loads.
    private void readCombo(String[] f) {
        if (comboCount() >= kMaxCombos) return;
        int number;
        try {
            if (!f[1].startsWith("COMBO")) return;
            number = Integer.parseInt(f[1].substring(5));
        } catch (NumberFormatException e) {
            return;
        }
        if (number < 1 || number > kMaxCombos || find(COMBO1 + number - 1) != null) return;
        try {
            float cx = Float.parseFloat(f[2]), cy = Float.parseFloat(f[3]);
            float k = Float.parseFloat(f[4]), alpha = Float.parseFloat(f[5]);
            int flags = Integer.parseInt(f[6]);
            if (!Float.isFinite(cx) || !Float.isFinite(cy) || !Float.isFinite(k) || !Float.isFinite(alpha)) return;
            String[] names = f[7].split(",");
            int[] members = new int[names.length];
            for (int i = 0; i < names.length; i++) {
                members[i] = memberFromSaveName(names[i]);
                if (members[i] < 0) return;
                for (int j = 0; j < i; j++) if (members[j] == members[i]) return;
            }
            if (members.length < 2) return;
            Control c = new Control(COMBO1 + number - 1, "", 0);
            c.setMembers(members);
            c.homeX = Math.max(-1f, Math.min(5f, cx));
            c.homeY = Math.max(-1f, Math.min(2f, cy));
            c.k = TouchSizeSlider.clamp(k);
            c.alpha = alpha < 0 ? -1f : Math.max(0.05f, Math.min(1f, alpha));
            c.shown = (flags & 1) != 0;
            c.sticky = (flags & 2) != 0;
            c.snap = (flags & 4) != 0;
            controls.add(c);
        } catch (NumberFormatException ignored) {
        }
    }

    // ------------------------------------------------------------------ touches

    /** A finger went down / moved (true = the pad state changed). */
    public boolean down(int pointer, float x, float y) {
        if (pointer < 0 || pointer >= pointerControl.length) return false;
        int best = -1;
        float bestD = Float.MAX_VALUE;
        // The nearest shown control within reach (sticks and the d-pad reach further: thumbs land loosely).
        for (int i = 0; i < controls.size(); i++) {
            Control c = controls.get(i);
            if (!c.shown) continue;  // S146: a hidden control is not there to touch
            float slack = (c.id == LSTICK || c.id == RSTICK) ? 1.5f : 1.35f;
            if (!c.hit(x, y, slack)) continue;
            float d = (x - c.cx) * (x - c.cx) + (y - c.cy) * (y - c.cy);
            if (d < bestD) { bestD = d; best = i; }
        }
        pointerX[pointer] = x;
        pointerY[pointer] = y;
        // S146: a sticky control holds on the tap and lets go on the next; the finger itself holds nothing.
        if (best >= 0 && controls.get(best).sticky && buttonLike(controls.get(best).id)) {
            controls.get(best).latched = !controls.get(best).latched;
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
            Control c = controls.get(pointerControl[p]);
            float x = pointerX[p], y = pointerY[p];
            if (c.isCombo()) {  // S159: one tap, every member down together (never 1 << the combo's own id)
                if (c.hit(x, y, 1.6f)) {
                    nb |= c.comboMask;
                    if (c.comboLt) nlt = 1;
                    if (c.comboRt) nrt = 1;
                }
                continue;
            }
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
            if (c.isCombo()) {
                nb |= c.comboMask;
                if (c.comboLt) nlt = 1;
                if (c.comboRt) nrt = 1;
            } else if (c.id == LT) nlt = 1;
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
        if (editing && cardFaded() && selected >= 0 && controls.get(selected).snap) drawSnapGrid(p);
        for (int i = 0; i < controls.size(); i++) {
            Control c = controls.get(i);
            if (!c.shown && !editing) continue;  // S146: hidden in a game, faded in the editor
            curAlpha = drawAlpha(c);
            int line = a(0xE6FFFFFF, 1), pressedFill = a(0x55FFFFFF, 1);
            if (c.isCombo()) {
                // S159: the gold pill. Pressed means a finger or a sticky hold is on the pill itself, which is
                // the honest signal (its members may be down some other way).
                boolean on = c.latched;
                for (int pc : pointerControl) on |= pc == i;
                p.roundRect(c.cx - c.hw, c.cy - c.r, c.cx + c.hw, c.cy + c.r, c.r,
                        a(on ? 0xFF6B4E08 : GOLD_BG, 1), true, 0);
                p.roundRect(c.cx - c.hw, c.cy - c.r, c.cx + c.hw, c.cy + c.r, c.r, a(GOLD, 1), false, stroke * 1.2f);
                drawMembers(p, c.members, c.cx, c.cy, 2 * c.hw - 0.03f * unit, c.r * 0.82f, true);
            } else switch (c.id) {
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
                    if (ps()) drawPsSymbol(p, c.id, c.cx, c.cy, c.r * 0.55f, a(color, 1));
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
        curAlpha = 1f;
        if (editing) drawEdit(p, stroke);
    }

    // A combo's members in a row, "L2 + [square]": text tokens, PlayStation shapes and d-pad arrows drawn with
    // lines. onPill colours them for the gold pill (the control's own opacity); in the card they take the card's
    // fade instead. The font shrinks to fit maxW rather than spilling.
    private float membersWidth(Painter p, int[] members, float size) {
        float w = 0;
        for (int i = 0; i < members.length; i++) {
            if (i > 0) w += p.textWidth(" + ", size);
            int m = members[i];
            w += tokenIsShape(m) || tokenIsArrow(m) ? size * 1.1f : p.textWidth(memberToken(m), size);
        }
        return w;
    }
    private void drawMembers(Painter p, int[] members, float cx, float cy, float maxW, float size, boolean onPill) {
        if (members.length == 0) return;
        float w = membersWidth(p, members, size);
        if (w > maxW && w > 0) { size *= maxW / w; w = maxW; }
        float x = cx - w / 2;
        for (int i = 0; i < members.length; i++) {
            if (i > 0) {
                float sw = p.textWidth(" + ", size);
                p.text(" + ", x + sw / 2, cy, size, onPill ? a(0xFFFFFFFF, 1) : ca(INK2));
                x += sw;
            }
            int m = members[i];
            if (tokenIsShape(m)) {
                int color = faceColorOf(m, 0);
                drawPsSymbol(p, m, x + size * 0.55f, cy, size * 0.5f, onPill ? a(color, 1) : ca(color | 0xFF000000));
                x += size * 1.1f;
            } else if (tokenIsArrow(m)) {
                drawArrow(p, m, x + size * 0.55f, cy, size * 0.45f, onPill ? a(GOLD, 1) : ca(GOLD));
                x += size * 1.1f;
            } else {
                String token = memberToken(m);
                float tw = p.textWidth(token, size);
                p.text(token, x + tw / 2, cy, size, onPill ? a(GOLD, 1) : ca(GOLD));
                x += tw;
            }
        }
    }
    private void drawArrow(Painter p, int id, float cx, float cy, float s, int color) {
        float w = Math.max(1.5f, s * 0.45f);
        switch (id) {
            case UP:
                p.line(cx - s, cy + s * 0.6f, cx, cy - s * 0.8f, color, w);
                p.line(cx, cy - s * 0.8f, cx + s, cy + s * 0.6f, color, w);
                break;
            case DOWN:
                p.line(cx - s, cy - s * 0.6f, cx, cy + s * 0.8f, color, w);
                p.line(cx, cy + s * 0.8f, cx + s, cy - s * 0.6f, color, w);
                break;
            case LEFT:
                p.line(cx + s * 0.6f, cy - s, cx - s * 0.8f, cy, color, w);
                p.line(cx - s * 0.8f, cy, cx + s * 0.6f, cy + s, color, w);
                break;
            default:  // RIGHT
                p.line(cx - s * 0.6f, cy - s, cx + s * 0.8f, cy, color, w);
                p.line(cx + s * 0.8f, cy, cx - s * 0.6f, cy + s, color, w);
                break;
        }
    }
    private void drawSnapGrid(Painter p) {
        float grid = kSnapGrid * unit;
        int color = 0x26FFFFFF;
        float w = Math.max(1f, 0.0015f * unit);
        for (float x = grid; x < width; x += grid) p.line(x, 0, x, height, color, w);
        for (float y = grid; y < height; y += grid) p.line(0, y, width, y, color, w);
    }

    // The editor on top: an outline per control (yellow while dragged, green on the selected one - it stays green
    // even where controls overlap, red where the rest clash), then the card, a notice, and any confirmation.
    private void drawEdit(Painter p, float stroke) {
        java.util.List<Object[]> b = boxes();
        for (int i = 0; i < controls.size(); i++) {
            Control c = controls.get(i);
            float[] q = (float[]) b.get(i)[1];
            boolean clash = false;
            for (int j = 0; j < controls.size() && !clash; j++) {
                if (j == i) continue;
                float[] o = (float[]) b.get(j)[1];
                clash = q[0] < o[2] && o[0] < q[2] && q[1] < o[3] && o[1] < q[3];
            }
            boolean dragged = false;
            for (int pc : pointerControl) dragged |= pc == i;
            int color = dragged ? 0xFFFFD54A : i == selected ? RING : clash ? 0xFFFF4D4D : 0x99FFFFFF;
            float pad = 0.012f * unit, hx = c.halfWidth() + pad, hy = c.r + pad;
            float w = stroke * (i == selected ? 1.7f : 1.3f);
            if (c.hw > 0) p.roundRect(c.cx - hx, c.cy - hy, c.cx + hx, c.cy + hy, hy * 0.6f, color, false, w);
            else p.circle(c.cx, c.cy, c.r + pad, color, false, w);
        }
        if (selected < 0 && !picker && !everSelected) drawInvitation(p, stroke);
        float[] card = cardBox();
        if (picker) drawPicker(p, card, stroke);
        else if (selected >= 0) drawSelectedCard(p, card, stroke);
        else drawTeachingCard(p, card, stroke);
        if (notice != null && System.currentTimeMillis() < noticeUntil) drawNotice(p);
        if (confirm != CONFIRM_NONE) drawConfirm(p, stroke);
    }
    // Dashed teal rings on a few controls while the teaching card shows: "tap one of these". Still, not pulsing -
    // the editor does not ask for frames while nothing moves.
    private void drawInvitation(Painter p, float stroke) {
        for (int id : new int[] {LT, DPAD, X}) {
            Control c = find(id);
            if (c == null) continue;
            float r = c.halfWidth() + 0.022f * unit;
            for (int i = 0; i < 16; i += 2) {
                double a0 = i * Math.PI / 8, a1 = (i + 1) * Math.PI / 8;
                p.line(c.cx + (float) Math.cos(a0) * r, c.cy + (float) Math.sin(a0) * r,
                        c.cx + (float) Math.cos(a1) * r, c.cy + (float) Math.sin(a1) * r, TEAL, stroke * 1.3f);
            }
        }
    }
    private void drawNotice(Painter p) {
        float size = 0.028f * unit;
        float w = p.textWidth(notice, size) + 0.07f * unit, h = 0.062f * unit;
        float cx = width / 2, cy = height - 0.05f * unit;
        p.roundRect(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, h / 2, 0xE6181E2E, true, 0);
        p.roundRect(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, h / 2, TEAL, false, Math.max(1.5f, 0.002f * unit));
        p.text(notice, cx, cy, size, INK);
    }

    private float fitSize(Painter p, String s, float size, float maxW) {
        float w = p.textWidth(s, size);
        return w > maxW && w > 0 ? Math.max(0.016f * unit, size * maxW / w) : size;
    }
    private void textLeft(Painter p, String s, float x, float cy, float size, int argb) {
        p.text(s, x + p.textWidth(s, size) / 2, cy, size, argb);
    }
    private void textRight(Painter p, String s, float x, float cy, float size, int argb) {
        p.text(s, x - p.textWidth(s, size) / 2, cy, size, argb);
    }
    private void cardBase(Painter p, float[] card, float stroke) {
        float r = 0.033f * unit;
        p.roundRect(card[0], card[1] + 0.008f * unit, card[2], card[3] + 0.008f * unit, r, ca(0x66000000), true, 0);
        p.roundRect(card[0], card[1], card[2], card[3], r, ca(CARD_BG), true, 0);
        p.roundRect(card[0], card[1], card[2], card[3], r, ca(CARD_EDGE), false, stroke);
    }
    private void divider(Painter p, float[] card, float y) {
        p.line(card[0] + pad(), y, card[2] - pad(), y, ca(ROW_EDGE), Math.max(1f, 0.0015f * unit));
    }
    private boolean actionDown(int action) {
        for (int a : pointerAction) if (a == action) return true;
        return false;
    }
    private void cardButton(Painter p, float[] box, String label, int action, boolean primary, boolean enabled,
                            boolean danger) {
        float r = 0.02f * unit;
        boolean down = enabled && actionDown(action);
        int fill = primary ? (down ? 0xFF25B8A6 : TEAL) : danger ? (down ? 0xFF4A2020 : 0xFF38202A)
                : (down ? 0xFF2C3750 : ROW_BG);
        p.roundRect(box[0], box[1], box[2], box[3], r, ca(fill), true, 0);
        p.roundRect(box[0], box[1], box[2], box[3], r, ca(primary ? TEAL : danger ? DANGER : ROW_EDGE), false,
                Math.max(1.5f, 0.002f * unit));
        float size = fitSize(p, label, 0.031f * unit, box[2] - box[0] - 0.03f * unit);
        int ink = primary ? ON_TEAL : danger ? DANGER : enabled ? INK : INK3;
        p.text(label, (box[0] + box[2]) / 2, (box[1] + box[3]) / 2, size, ca(ink));
    }
    private void closeButton(Painter p, float[] card, int action, float stroke) {
        float[] box = closeBox(card);
        float cx = (box[0] + box[2]) / 2, cy = (box[1] + box[3]) / 2, r = (box[2] - box[0]) / 2;
        p.circle(cx, cy, r, ca(actionDown(action) ? 0xFF2C3750 : ROW_BG), true, 0);
        p.circle(cx, cy, r, ca(ROW_EDGE), false, stroke);
        float s = r * 0.42f, w = Math.max(2f, 0.004f * unit);
        p.line(cx - s, cy - s, cx + s, cy + s, ca(INK), w);
        p.line(cx - s, cy + s, cx + s, cy - s, ca(INK), w);
    }
    // The selected control's name for the card's title, in the player's language and button style.
    private String titleName(Control c) {
        if (c.isCombo()) return "Combo " + (c.id - COMBO1 + 1);
        switch (c.id) {
            case LSTICK: return t("Left stick", "Stik kiri");
            case RSTICK: return t("Right stick", "Stik kanan");
            case DPAD: return "D-Pad";
            case A: case B: case X: case Y: return memberName(c.id);
            case BACK: return memberName(BACK);
            case START: return "Start";
            default: return displayLabel(c);
        }
    }
    private void drawSelectedCard(Painter p, float[] card, float stroke) {
        Control c = controls.get(selected);
        cardBase(p, card, stroke);
        float innerL = card[0] + pad(), innerR = card[2] - pad();
        // The head: a miniature of the control, its name, the drag / pinch hint, a Hidden badge when it is hidden.
        drawMini(p, c, innerL + 0.033f * unit, card[1] + 0.062f * unit, stroke);
        float titleX = innerL + 0.085f * unit;
        String title = titleName(c);
        textLeft(p, title, titleX, card[1] + 0.052f * unit,
                fitSize(p, title, 0.042f * unit, innerR - titleX - 0.09f * unit), ca(INK));
        String hint = t("Drag to move \u00b7 pinch to resize", "Seret untuk memindah \u00b7 cubit untuk ukuran");
        textLeft(p, hint, titleX, card[1] + 0.093f * unit,
                fitSize(p, hint, 0.024f * unit, innerR - titleX - 0.09f * unit), ca(INK2));
        if (!c.shown) {
            String badge = t("Hidden", "Disembunyikan");
            float bw = p.textWidth(badge, 0.022f * unit) + 0.03f * unit, bh = 0.04f * unit;
            float bx = innerR - 0.085f * unit - bw, by = card[1] + 0.032f * unit;
            p.roundRect(bx, by, bx + bw, by + bh, bh / 2, ca(0xFF38202A), true, 0);
            p.roundRect(bx, by, bx + bw, by + bh, bh / 2, ca(DANGER), false, Math.max(1.5f, 0.002f * unit));
            p.text(badge, bx + bw / 2, by + bh / 2, 0.022f * unit, ca(DANGER));
        }
        closeButton(p, card, ACT_CLOSE, stroke);
        divider(p, card, card[1] + 0.118f * unit);
        if (c.isCombo()) drawComboRow(p, card, c);
        drawCardSlider(p, card, stroke, true, t("Size", "Ukuran"),
                TouchSizeSlider.tFromK(c.k), Math.round(c.k * 100) + "%", true);
        float alpha = c.alpha >= 0 ? c.alpha : globalAlpha;
        String alphaText = Math.round(alpha * 100) + "%"
                + (c.alpha < 0 ? t(" \u00b7 global", " \u00b7 ikut global") : "");
        drawCardSlider(p, card, stroke, false, t("Opacity", "Opasitas"),
                (alpha - 0.05f) / 0.95f, alphaText, false);
        drawToggleRow(p, card, TOGGLE_SHOWN, t("Shown", "Ditampilkan"), t("Visible in game", "Tampil di game"),
                c.shown, true);
        boolean stickyOffered = buttonLike(c.id);
        drawToggleRow(p, card, TOGGLE_STICKY, t("Stays down", "Tetap tertekan"),
                stickyOffered ? t("Tap = held down", "Ketuk = tertahan")
                        : t("Not for sticks / D-pad", "Tidak untuk stick / D-pad"),
                c.sticky, stickyOffered);
        drawToggleRow(p, card, TOGGLE_SNAP, "Snap", t("Sticks to the grid", "Menempel ke kisi"), c.snap, true);
        divider(p, card, footerBox(card, 0)[1] - 0.02f * unit);
        cardButton(p, footerBox(card, 0), t("Cancel", "Batal"), ACT_CANCEL, false, true, false);
        cardButton(p, footerBox(card, 1), t("Reset this", "Atur ulang ini"), ACT_RESET_THIS, false, true, false);
        cardButton(p, footerBox(card, 2), t("Done", "Selesai"), ACT_DONE, true, true, false);
    }
    private void drawComboRow(Painter p, float[] card, Control c) {
        float[] row = comboRowBox(card);
        p.roundRect(row[0], row[1], row[2], row[3], 0.018f * unit, ca(GOLD_BG), true, 0);
        p.roundRect(row[0], row[1], row[2], row[3], 0.018f * unit, ca(GOLD), false, Math.max(1.5f, 0.002f * unit));
        float cy = (row[1] + row[3]) / 2;
        String label = t("Contains:", "Isi:");
        textLeft(p, label, row[0] + 0.02f * unit, cy, 0.026f * unit, ca(INK2));
        String members = membersText(c.members);
        float mx = row[0] + 0.02f * unit + p.textWidth(label, 0.026f * unit) + 0.018f * unit;
        float maxW = comboRowButton(card, false)[0] - mx - 0.015f * unit;
        textLeft(p, members, mx, cy, fitSize(p, members, 0.03f * unit, maxW), ca(GOLD));
        cardButton(p, comboRowButton(card, false), t("Change", "Ubah"), ACT_COMBO_CHANGE, false, true, false);
        cardButton(p, comboRowButton(card, true), t("Delete", "Hapus"), ACT_COMBO_DELETE, false, true, true);
    }
    private void drawMini(Painter p, Control c, float cx, float cy, float stroke) {
        float r = 0.033f * unit;
        if (c.isCombo()) {
            p.roundRect(cx - r * 1.25f, cy - r * 0.75f, cx + r * 1.25f, cy + r * 0.75f, r * 0.75f, ca(GOLD_BG), true, 0);
            p.roundRect(cx - r * 1.25f, cy - r * 0.75f, cx + r * 1.25f, cy + r * 0.75f, r * 0.75f, ca(GOLD), false, stroke);
            p.text("+", cx, cy, r * 1.1f, ca(GOLD));
            return;
        }
        switch (c.id) {
            case A: case B: case X: case Y: {
                int color = faceColor(c);
                p.circle(cx, cy, r, ca(color | 0xFF000000), true, 0);
                if (ps()) drawPsSymbol(p, c.id, cx, cy, r * 0.55f, ca(0xFFFFFFFF));
                else p.text(c.label, cx, cy, r * 0.95f, ca(0xFFFFFFFF));
                break;
            }
            case LSTICK: case RSTICK:
                p.circle(cx, cy, r, ca(ROW_BG), true, 0);
                p.circle(cx, cy, r, ca(INK2), false, stroke);
                p.circle(cx, cy, r * 0.45f, ca(INK2), true, 0);
                break;
            case DPAD: {
                float arm = r, half = r * 0.34f;
                p.roundRect(cx - half, cy - arm, cx + half, cy + arm, half * 0.4f, ca(ROW_BG), true, 0);
                p.roundRect(cx - arm, cy - half, cx + arm, cy + half, half * 0.4f, ca(ROW_BG), true, 0);
                p.roundRect(cx - half, cy - arm, cx + half, cy + arm, half * 0.4f, ca(INK2), false, stroke);
                p.roundRect(cx - arm, cy - half, cx + arm, cy + half, half * 0.4f, ca(INK2), false, stroke);
                break;
            }
            default: {  // the pills and L3 / R3
                float hw = c.hw > 0 ? r * 1.3f : r, hh = c.hw > 0 ? r * 0.75f : r;
                if (c.hw > 0) {
                    p.roundRect(cx - hw, cy - hh, cx + hw, cy + hh, hh * 0.6f, ca(ROW_BG), true, 0);
                    p.roundRect(cx - hw, cy - hh, cx + hw, cy + hh, hh * 0.6f, ca(INK2), false, stroke);
                } else {
                    p.circle(cx, cy, r, ca(ROW_BG), true, 0);
                    p.circle(cx, cy, r, ca(INK2), false, stroke);
                }
                String label = displayLabel(c);
                p.text(label, cx, cy, hh * (label.length() > 2 ? 0.85f : 1.05f), ca(INK));
                break;
            }
        }
    }
    private void drawCardSlider(Painter p, float[] card, float stroke, boolean size, String label, float t,
                                String value, boolean centreTick) {
        float[] track = size ? sizeTrack() : opacityTrack();
        float labelY = sliderLabelY(card, size), cy = track[1];
        textLeft(p, label, card[0] + pad(), labelY, 0.032f * unit, ca(INK));
        float valueSize = fitSize(p, value, 0.036f * unit, 0.24f * unit);
        textRight(p, value, card[2] - pad(), labelY, valueSize, ca(TEAL));
        stepper(p, stepperBox(card, size, false), false, size ? ACT_STEP_SIZE_DOWN : ACT_STEP_OPACITY_DOWN);
        stepper(p, stepperBox(card, size, true), true, size ? ACT_STEP_SIZE_UP : ACT_STEP_OPACITY_UP);
        float knobX = track[0] + (track[2] - track[0]) * Math.max(0f, Math.min(1f, t));
        p.line(track[0], cy, track[2], cy, ca(0xFF3A465E), stroke * 1.6f);
        if (centreTick) {
            float mid = (track[0] + track[2]) / 2;
            p.line(mid, cy - 0.016f * unit, mid, cy + 0.016f * unit, ca(INK2), stroke);
            p.text("100", mid - 0.038f * unit, cy + 0.034f * unit, 0.02f * unit, ca(INK3));
        }
        p.line(track[0], cy, knobX, cy, ca(TEAL), stroke * 2f);
        p.circle(knobX, cy, 0.027f * unit, ca(0xFFFFFFFF), true, 0);
        p.circle(knobX, cy, 0.027f * unit, ca(TEAL), false, stroke * 1.4f);
    }
    private void stepper(Painter p, float[] box, boolean up, int action) {
        float cx = (box[0] + box[2]) / 2, cy = (box[1] + box[3]) / 2, r = 0.031f * unit;
        p.circle(cx, cy, r, ca(actionDown(action) ? 0xFF2C3750 : ROW_BG), true, 0);
        p.circle(cx, cy, r, ca(ROW_EDGE), false, Math.max(1.5f, 0.002f * unit));
        float s = r * 0.45f, w = Math.max(2f, 0.0045f * unit);
        p.line(cx - s, cy, cx + s, cy, ca(INK), w);
        if (up) p.line(cx, cy - s, cx, cy + s, ca(INK), w);
    }
    private void drawToggleRow(Painter p, float[] card, int which, String label, String sub, boolean on,
                               boolean enabled) {
        float[] row = toggleRowBox(card, which);
        boolean down = enabled && actionDown(ACT_TOGGLE + which);
        p.roundRect(row[0], row[1], row[2], row[3], 0.018f * unit, ca(down ? 0xFF2C3750 : ROW_BG), true, 0);
        p.roundRect(row[0], row[1], row[2], row[3], 0.018f * unit, ca(ROW_EDGE), false, Math.max(1.5f, 0.002f * unit));
        float cy = (row[1] + row[3]) / 2;
        int ink = enabled ? INK : INK3, ink2 = enabled ? INK2 : INK3;
        textLeft(p, label, row[0] + 0.022f * unit, cy - 0.013f * unit, 0.029f * unit, ca(ink));
        textLeft(p, sub, row[0] + 0.022f * unit, cy + 0.016f * unit,
                fitSize(p, sub, 0.02f * unit, row[2] - row[0] - 0.24f * unit), ca(ink2));
        float sw = 0.085f * unit, sh = 0.042f * unit, sl = row[2] - 0.022f * unit - sw, stop = cy - sh / 2;
        String word = on ? t("On", "Hidup") : t("Off", "Mati");
        textRight(p, word, sl - 0.018f * unit, cy, 0.027f * unit, ca(enabled && on ? TEAL : INK2));
        p.roundRect(sl, stop, sl + sw, stop + sh, sh / 2, ca(enabled && on ? TEAL_DARK : 0xFF39415A), true, 0);
        p.roundRect(sl, stop, sl + sw, stop + sh, sh / 2, ca(enabled && on ? TEAL : ROW_EDGE), false,
                Math.max(1.5f, 0.002f * unit));
        float knobR = sh * 0.38f;
        p.circle(on ? sl + sw - sh / 2 : sl + sh / 2, cy, knobR, ca(enabled && on ? TEAL : 0xFFC9CDD3), true, 0);
    }

    private void drawTeachingCard(Painter p, float[] card, float stroke) {
        cardBase(p, card, stroke);
        float cx = (card[0] + card[2]) / 2;
        p.text(t("Edit buttons", "Ubah tombol"), cx, card[1] + 0.075f * unit, 0.045f * unit, ca(INK));
        String sub = t("Tap any button to start editing it.", "Ketuk tombol apa saja untuk mulai mengatur.");
        p.text(sub, cx, card[1] + 0.125f * unit,
                fitSize(p, sub, 0.026f * unit, card[2] - card[0] - 2 * pad()), ca(INK2));
        String[][] steps = {
            {t("Tap a button", "Ketuk tombol"), t("Pick the button", "Pilih tombol yang"), t("to change", "mau diubah")},
            {t("Drag / pinch", "Seret / cubit"), t("Move it, resize it", "Pindah posisi,"), t("", "ubah ukuran")},
            {t("Adjust in the panel", "Atur di panel"), t("Size, opacity,", "Ukuran, opasitas,"), t("show / hide", "tampil / sembunyi")}};
        float gap = 0.014f * unit, innerW = card[2] - card[0] - 2 * pad();
        float stepW = (innerW - 2 * gap) / 3, stepTop = card[1] + 0.165f * unit, stepH = 0.175f * unit;
        for (int i = 0; i < 3; i++) {
            float l = card[0] + pad() + i * (stepW + gap);
            p.roundRect(l, stepTop, l + stepW, stepTop + stepH, 0.02f * unit, ca(ROW_BG), true, 0);
            p.roundRect(l, stepTop, l + stepW, stepTop + stepH, 0.02f * unit, ca(ROW_EDGE), false,
                    Math.max(1.5f, 0.002f * unit));
            float nr = 0.026f * unit;
            p.circle(l + 0.02f * unit + nr, stepTop + 0.02f * unit + nr, nr, ca(TEAL), true, 0);
            p.text(String.valueOf(i + 1), l + 0.02f * unit + nr, stepTop + 0.02f * unit + nr, 0.03f * unit, ca(ON_TEAL));
            float tx = l + 0.02f * unit, maxW = stepW - 0.04f * unit;
            textLeft(p, steps[i][0], tx, stepTop + 0.105f * unit, fitSize(p, steps[i][0], 0.028f * unit, maxW), ca(INK));
            textLeft(p, steps[i][1], tx, stepTop + 0.135f * unit, fitSize(p, steps[i][1], 0.022f * unit, maxW), ca(INK2));
            if (!steps[i][2].isEmpty())
                textLeft(p, steps[i][2], tx, stepTop + 0.16f * unit, fitSize(p, steps[i][2], 0.022f * unit, maxW), ca(INK2));
        }
        String note1 = t("Hidden buttons stay faintly visible here", "Tombol yang disembunyikan tetap terlihat samar di sini,");
        String note2 = t("so they can be shown again.", "supaya bisa ditampilkan lagi.");
        float noteMax = innerW;
        p.text(note1, cx, card[1] + 0.395f * unit, fitSize(p, note1, 0.024f * unit, noteMax), ca(INK2));
        p.text(note2, cx, card[1] + 0.43f * unit, fitSize(p, note2, 0.024f * unit, noteMax), ca(INK2));
        boolean full = comboCount() >= kMaxCombos;
        cardButton(p, teachingButton(card, true), t("+ Add combo", "+ Tambah combo"), ACT_ADD_COMBO, false, !full, false);
        cardButton(p, teachingButton(card, false), t("Reset all", "Atur ulang semua"), ACT_RESET_ALL, false, true, false);
        if (full) {
            String fullNote = t("Up to 4 combos - delete one to add another.",
                    "Maksimal 4 combo \u2014 hapus satu dulu untuk menambah lagi.");
            p.text(fullNote, cx, card[1] + 0.578f * unit, fitSize(p, fullNote, 0.022f * unit, innerW), ca(DANGER));
        }
        divider(p, card, footerBox(card, 0)[1] - 0.02f * unit);
        cardButton(p, footerBox(card, 0), t("Cancel", "Batal"), ACT_CANCEL, false, true, false);
        cardButton(p, footerBox(card, 2), t("Done", "Selesai"), ACT_DONE, true, true, false);
    }

    private void drawPicker(Painter p, float[] card, float stroke) {
        cardBase(p, card, stroke);
        float innerL = card[0] + pad(), innerR = card[2] - pad();
        String title = pickerFor >= 0 ? t("Edit combo", "Ubah combo") : t("Add combo", "Tambah combo");
        textLeft(p, title, innerL, card[1] + 0.055f * unit, 0.042f * unit, ca(INK));
        String sub = t("Tap 2 or more buttons to combine into one.",
                "Ketuk 2 tombol atau lebih yang mau digabung jadi satu.");
        textLeft(p, sub, innerL, card[1] + 0.095f * unit,
                fitSize(p, sub, 0.024f * unit, innerR - innerL - 0.09f * unit), ca(INK2));
        closeButton(p, card, ACT_PICKER_CANCEL, stroke);
        divider(p, card, card[1] + 0.118f * unit);
        for (int i = 0; i < kPickerMembers.length; i++) {
            float[] chip = chipBox(card, i);
            boolean picked = pickerPicked[i];
            boolean down = actionDown(ACT_CHIP + i);
            p.roundRect(chip[0], chip[1], chip[2], chip[3], 0.018f * unit,
                    ca(picked ? TEAL_DARK : down ? 0xFF2C3750 : ROW_BG), true, 0);
            p.roundRect(chip[0], chip[1], chip[2], chip[3], 0.018f * unit, ca(picked ? TEAL : ROW_EDGE), false,
                    Math.max(1.5f, 0.002f * unit));
            String label = memberName(kPickerMembers[i]);
            float cy = (chip[1] + chip[3]) / 2;
            float size = fitSize(p, label, 0.03f * unit, chip[2] - chip[0] - (picked ? 0.075f * unit : 0.03f * unit));
            float labelCx = (chip[0] + chip[2]) / 2 - (picked ? 0.018f * unit : 0);
            p.text(label, labelCx, cy, size, ca(INK));
            if (picked) {
                float tx = chip[2] - 0.032f * unit, tr = 0.02f * unit;
                p.circle(tx, cy, tr, ca(TEAL), true, 0);
                float w = Math.max(2f, 0.004f * unit);
                p.line(tx - tr * 0.45f, cy, tx - tr * 0.1f, cy + tr * 0.4f, ca(ON_TEAL), w);
                p.line(tx - tr * 0.1f, cy + tr * 0.4f, tx + tr * 0.5f, cy - tr * 0.45f, ca(ON_TEAL), w);
            }
        }
        // The result, as the gold pill it will become.
        float previewCy = card[1] + 0.505f * unit;
        textLeft(p, t("Result:", "Hasilnya:"), innerL, previewCy, 0.027f * unit, ca(INK2));
        int[] members = pickerMembers();
        float pillCx = (card[0] + card[2]) / 2, pillH = 0.07f * unit;
        float pillW = Math.max(0.17f * unit, Math.min(0.40f * unit,
                membersWidth(p, members, 0.036f * unit) + 0.07f * unit));
        p.roundRect(pillCx - pillW / 2, previewCy - pillH / 2, pillCx + pillW / 2, previewCy + pillH / 2,
                pillH / 2, ca(GOLD_BG), true, 0);
        p.roundRect(pillCx - pillW / 2, previewCy - pillH / 2, pillCx + pillW / 2, previewCy + pillH / 2,
                pillH / 2, ca(GOLD), false, Math.max(1.5f, 0.002f * unit));
        if (members.length == 0) p.text("?", pillCx, previewCy, 0.036f * unit, ca(INK3));
        else drawMembers(p, members, pillCx, previewCy, pillW - 0.04f * unit, 0.036f * unit, false);
        String oneTap = t("one tap presses them all", "satu ketukan saja");
        textLeft(p, oneTap, pillCx + pillW / 2 + 0.025f * unit, previewCy,
                fitSize(p, oneTap, 0.024f * unit, innerR - pillCx - pillW / 2 - 0.025f * unit), ca(INK2));
        divider(p, card, footerBox(card, 0)[1] - 0.02f * unit);
        cardButton(p, footerBox(card, 0), t("Cancel", "Batal"), ACT_PICKER_CANCEL, false, true, false);
        String note = pickerDuplicate() ? t("That combo already exists", "Combo ini sudah ada")
                : t("Up to 4 combos", "Maksimal 4 combo");
        float[] mid = footerBox(card, 1);
        p.text(note, (mid[0] + mid[2]) / 2, (mid[1] + mid[3]) / 2,
                fitSize(p, note, 0.024f * unit, mid[2] - mid[0]), ca(pickerDuplicate() ? DANGER : INK3));
        cardButton(p, footerBox(card, 2), pickerFor >= 0 ? t("Save", "Simpan") : t("Create combo", "Buat combo"),
                ACT_PICKER_CREATE, true, pickerCanCreate(), false);
    }

    private void drawConfirm(Painter p, float stroke) {
        p.roundRect(0, 0, width, height, 0, 0x66000000, true, 0);
        float[] box = confirmBox();
        alphaOverride = 1f;  // the question itself never fades
        cardBase(p, box, stroke);
        String title, body1, body2, ok;
        switch (confirm) {
            case CONFIRM_RESET_ALL:
                title = t("Reset all buttons?", "Atur ulang semua tombol?");
                body1 = t("Every button returns to its default place", "Posisi dan pengaturan semua tombol kembali");
                body2 = t("and settings, combos are deleted.", "ke bawaan, combo dihapus.");
                ok = t("Reset", "Atur ulang");
                break;
            case CONFIRM_DELETE_COMBO:
                title = t("Delete this combo?", "Hapus combo ini?");
                body1 = selected >= 0 ? membersText(controls.get(selected).members) : "";
                body2 = "";
                ok = t("Delete", "Hapus");
                break;
            default:  // CONFIRM_DISCARD
                title = t("Discard changes?", "Buang perubahan?");
                body1 = t("Unsaved changes will be lost.", "Perubahan yang belum disimpan akan hilang.");
                body2 = "";
                ok = t("Discard", "Buang");
                break;
        }
        float cx = (box[0] + box[2]) / 2, maxW = box[2] - box[0] - 2 * pad();
        p.text(title, cx, box[1] + 0.07f * unit, fitSize(p, title, 0.04f * unit, maxW), ca(INK));
        if (!body1.isEmpty())
            p.text(body1, cx, box[1] + 0.13f * unit, fitSize(p, body1, 0.026f * unit, maxW), ca(INK2));
        if (!body2.isEmpty())
            p.text(body2, cx, box[1] + 0.168f * unit, fitSize(p, body2, 0.026f * unit, maxW), ca(INK2));
        String cancelLabel = confirm == CONFIRM_DISCARD ? t("Keep editing", "Tetap di sini") : t("Cancel", "Batal");
        cardButton(p, confirmButton(false), cancelLabel, ACT_CONFIRM_CANCEL, false, true, false);
        cardButton(p, confirmButton(true), ok, ACT_CONFIRM_OK, false, true, true);
        alphaOverride = -1f;
    }

    // S141 (button style): the PlayStation shapes, drawn with lines and a circle (PES's drawPsSymbol) - no text
    // glyphs, whose font is not guaranteed to have them. s is the symbol's half size.
    private void drawPsSymbol(Painter p, int id, float cx, float cy, float s, int color) {
        float w = Math.max(1.5f, s * 0.32f);
        switch (id) {
            case A:  // cross: two diagonal lines
                p.line(cx - s, cy - s, cx + s, cy + s, color, w);
                p.line(cx - s, cy + s, cx + s, cy - s, color, w);
                break;
            case B:  // circle
                p.circle(cx, cy, s, color, false, w);
                break;
            case X: {  // square: four lines
                float q = s * 0.9f;
                p.line(cx - q, cy - q, cx + q, cy - q, color, w);
                p.line(cx + q, cy - q, cx + q, cy + q, color, w);
                p.line(cx + q, cy + q, cx - q, cy + q, color, w);
                p.line(cx - q, cy + q, cx - q, cy - q, color, w);
                break;
            }
            default: {  // triangle: three lines
                float x0 = cx, y0 = cy - s * 1.05f, x1 = cx + s * 1.1f, y1 = cy + s * 0.85f, x2 = cx - s * 1.1f;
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
