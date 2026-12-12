// S114 lane PADSIZE + S146 (the button editor): the per-control settings of the touch controls on the PC
// (TouchSizeSlider.java, TouchPad.java): the size slider's maths, the selected control's panel (size and opacity
// sliders, Shown / Sticky / Snap switches, the panel flipping away from a low control), pinch to resize, reset this /
// reset all, the face buttons moving and sizing on their own, sticky holds and hidden controls in a game, and the
// saved layout (round trip, old files read the same, new keyword lines an old build skips, broken lines skipped).
// Exit code 1 when a check fails. Built and run by tools/android/touch_preview.ps1.
//   java TouchSizeTest [WIDTH HEIGHT SIZE%]
import com.unknuw.wwe2k14.unofficial.TouchPad;
import com.unknuw.wwe2k14.unofficial.TouchSizeSlider;

public class TouchSizeTest {
    static int failures = 0;
    static void check(String what, boolean ok) {
        System.out.println((ok ? "ok    " : "FAIL  ") + what);
        if (!ok) failures++;
    }
    static boolean near(float a, float b, float tol) { return Math.abs(a - b) <= tol; }

    static float[] box(TouchPad t, String name) {
        for (Object[] o : t.boxes()) if (o[0].equals(name)) return (float[]) o[1];
        return null;
    }
    static float halfW(TouchPad t, String name) { float[] b = box(t, name); return (b[2] - b[0]) / 2; }
    static float[] centreOf(float[] r) { return new float[] {(r[0] + r[2]) / 2, (r[1] + r[3]) / 2}; }
    /** A tap in the editor (down + up at the same spot); returns what editUp said. */
    static int tap(TouchPad t, int pointer, float x, float y) {
        t.editDown(pointer, x, y);
        return t.editUp(pointer, x, y);
    }
    static int tapBox(TouchPad t, float[] r) { float[] c = centreOf(r); return tap(t, 0, c[0], c[1]); }

    /** A Painter that only counts calls (the drawing must run, panel and all, without throwing). */
    static final class Count implements TouchPad.Painter {
        int n;
        public void circle(float cx, float cy, float r, int argb, boolean fill, float stroke) { n++; }
        public void roundRect(float l, float t, float r, float b, float radius, int argb, boolean fill, float stroke) { n++; }
        public void line(float x0, float y0, float x1, float y1, int argb, float stroke) { n++; }
        public void text(String s, float cx, float cy, float size, int argb) { n++; }
        public float textWidth(String s, float size) { return s.length() * size * 0.55f; }
    }

    /** A Painter that records the texts drawn (with their alpha) and counts the lines and circles. */
    static final class Record implements TouchPad.Painter {
        java.util.Map<String, Integer> texts = new java.util.HashMap<>();
        int lines, circles;
        public void circle(float cx, float cy, float r, int argb, boolean fill, float stroke) { circles++; }
        public void roundRect(float l, float t, float r, float b, float radius, int argb, boolean fill, float stroke) { }
        public void line(float x0, float y0, float x1, float y1, int argb, float stroke) { lines++; }
        public void text(String s, float cx, float cy, float size, int argb) { texts.put(s, argb); }
        public float textWidth(String s, float size) { return s.length() * size * 0.55f; }
    }

    public static void main(String[] args) {
        int w = args.length > 1 ? Integer.parseInt(args[0]) : 3168, h = args.length > 1 ? Integer.parseInt(args[1]) : 1440;
        int size = args.length > 2 ? Integer.parseInt(args[2]) : 100;

        // 1. The size slider's maths.
        check("slider: left end 50%, middle 100%, right end 200%", TouchSizeSlider.kFromT(0) == 0.5f
                && TouchSizeSlider.kFromT(0.5f) == 1f && TouchSizeSlider.kFromT(1) == 2f);
        check("slider: snaps to exactly 100% near the middle", TouchSizeSlider.kFromT(0.51f) == 1f && TouchSizeSlider.kFromT(0.49f) == 1f);
        check("slider: past the ends stays in range", TouchSizeSlider.kFromT(-3) == 0.5f && TouchSizeSlider.kFromT(7) == 2f);
        check("slider: position <-> size round trip", near(TouchSizeSlider.tFromK(TouchSizeSlider.kFromT(0.8f)), 0.8f, 1e-4f)
                && near(TouchSizeSlider.tFromK(TouchSizeSlider.kFromT(0.2f)), 0.2f, 1e-4f));
        check("slider: a broken saved size reads as 100%, out of range is held in", TouchSizeSlider.clamp(Float.NaN) == 1f
                && TouchSizeSlider.clamp(9) == 2f && TouchSizeSlider.clamp(0.1f) == 0.5f);

        // 2. Selecting a control opens its panel along the bottom; a tap on nothing puts it away.
        TouchPad e = new TouchPad();
        e.layout(w, h, size, 70);
        float H = e.unit();
        float lsR = halfW(e, "LSTICK");
        float[] dpBox = box(e, "DPAD").clone(), ls0 = e.centre(TouchPad.LSTICK);
        e.startEdit();
        check("editor: nothing selected at the start, no panel", e.panelBox() == null && e.selectedControl() == -1);
        tap(e, 0, ls0[0], ls0[1]);
        float[] panel = e.panelBox();
        check("editor: a tap on the left stick selects it and opens the panel at the bottom",
                e.selectedControl() == TouchPad.LSTICK && panel != null && panel[1] > h / 2 && near(panel[3], h, 1));
        check("editor: the stick offers no Sticky switch", e.toggleBox(TouchPad.TOGGLE_STICKY) == null
                && e.toggleBox(TouchPad.TOGGLE_SHOWN) != null && e.toggleBox(TouchPad.TOGGLE_SNAP) != null);
        Count cnt = new Count();
        e.draw(cnt);
        check("editor: draws with the panel showing", cnt.n > 0);
        tap(e, 0, w / 2f, h * 0.35f);
        check("editor: a tap on nothing puts the panel away", e.panelBox() == null && e.selectedControl() == -1);

        // The panel's size slider scales that control alone, live; the centre stays.
        tap(e, 0, ls0[0], ls0[1]);
        float[] track = e.sizeTrack();
        float knob130 = track[0] + (track[2] - track[0]) * TouchSizeSlider.tFromK(1.3f);
        check("panel: a finger on the size slider is the slider (not a drag of the stick)", e.editDown(0, knob130, track[1]));
        check("panel: the stick took the size at once", near(e.controlSize(TouchPad.LSTICK), 1.3f, 1e-3f)
                && near(halfW(e, "LSTICK"), lsR * 1.3f, 0.5f));
        float[] ls1 = e.centre(TouchPad.LSTICK);
        check("panel: sizing keeps the stick's centre", near(ls1[0], ls0[0], 0.5f) && near(ls1[1], ls0[1], 0.5f));
        float[] dpNow = box(e, "DPAD");
        check("panel: the other controls keep their size", dpNow[0] == dpBox[0] && dpNow[2] == dpBox[2]
                && e.controlSize(TouchPad.DPAD) == 1f);
        e.editMove(0, track[0] - 10 * H, track[1]);  // slid far past the left end
        check("panel: sliding live to the left end: 50%", e.controlSize(TouchPad.LSTICK) == 0.5f
                && near(halfW(e, "LSTICK"), lsR * 0.5f, 0.5f));
        e.editMove(0, knob130, track[1]);
        e.editUp(0, knob130, track[1]);
        check("panel: lifting the finger keeps the size", near(e.controlSize(TouchPad.LSTICK), 1.3f, 1e-3f));

        // The opacity slider sets the control's own opacity; untouched controls follow the launcher's.
        float[] otrack = e.opacityTrack();
        float knob40 = otrack[0] + (otrack[2] - otrack[0]) * ((0.4f - 0.05f) / 0.95f);
        e.editDown(0, knob40, otrack[1]);
        e.editUp(0, knob40, otrack[1]);
        check("panel: the opacity slider sets the stick's own opacity", near(e.controlAlpha(TouchPad.LSTICK), 0.4f, 1e-3f)
                && e.controlAlpha(TouchPad.DPAD) == -1f);

        // 3. The face buttons move and size on their own now (S146).
        float[] a0 = e.centre(TouchPad.A), y0 = e.centre(TouchPad.Y);
        float aR = halfW(e, "A");
        tap(e, 0, a0[0], a0[1]);
        check("editor: a tap on A selects A alone", e.selectedControl() == TouchPad.A);
        e.setControlSize(TouchPad.B, 1.5f);
        check("editor: sizing B leaves A and Y alone", e.controlSize(TouchPad.B) == 1.5f
                && e.controlSize(TouchPad.A) == 1f && e.controlSize(TouchPad.Y) == 1f
                && near(halfW(e, "B"), aR * 1.5f, 0.5f) && near(halfW(e, "A"), aR, 0.5f));
        e.editDown(0, a0[0], a0[1]);
        e.editMove(0, a0[0] - 0.1f * H, a0[1]);
        e.editUp(0, a0[0] - 0.1f * H, a0[1]);
        check("editor: dragging A leaves Y where it was", near(e.centre(TouchPad.A)[0], a0[0] - 0.1f * H, 1)
                && near(e.centre(TouchPad.Y)[0], y0[0], 1) && near(e.centre(TouchPad.Y)[1], y0[1], 1));

        // DONE keeps it all; the text names it.
        float[] done = e.editButtonCentre(TouchPad.EDIT_DONE);
        e.editDown(1, done[0], done[1]);
        check("editor: DONE", e.editUp(1, done[0], done[1]) == TouchPad.EDIT_DONE && e.moved());
        e.endEdit(true);
        String text = e.layoutText();
        System.out.print(text);
        check("saved: sizes and opacity written as keyword lines", text.contains("\nSIZE LSTICK 1.3000\n")
                && text.contains("\nSIZE B 1.5000\n") && text.contains("\nALPHA LSTICK 0.4000\n")
                && !text.contains("SIZE DPAD") && !text.contains("\nY "));

        // 4. A build from before reads only 3-field lines whose first field is a control's name: the keywords are none
        // of them, so it keeps the places and skips the rest.
        boolean skipped = true;
        for (String line : text.split("\n")) {
            String[] f = line.trim().split("\\s+");
            if (f.length != 3) continue;
            if (!f[0].equals("SIZE") && !f[0].equals("ALPHA") && !f[0].equals("HIDE")
                    && !f[0].equals("STICKY") && !f[0].equals("SNAP")) continue;
            for (Object[] o : e.boxes()) if (o[0].equals(f[0])) skipped = false;
        }
        check("saved: an old build skips the keyword lines (no control is named SIZE / ALPHA / HIDE / STICKY / SNAP)", skipped);

        // 5. The text in a fresh pad: the same settings; the touch area follows the drawn size.
        TouchPad g = new TouchPad();
        g.setLayoutText(text);
        g.layout(w, h, size, 70);
        check("saved layout: size and opacity read back", near(g.controlSize(TouchPad.LSTICK), 1.3f, 1e-3f)
                && near(g.controlAlpha(TouchPad.LSTICK), 0.4f, 1e-3f)
                && near(halfW(g, "LSTICK"), lsR * 1.3f, 0.5f));
        TouchPad plain = new TouchPad();
        plain.layout(w, h, size, 70);
        float tx = ls0[0] + 1.6f * lsR, ty = ls0[1];  // past the plain stick's reach (1.5 x), inside the 1.3 x one's
        check("touch: the plain stick does not reach 1.6 radii out", !plain.down(0, tx, ty));
        check("touch: the 1.3 x stick does (its touch area follows its size)", g.down(0, tx, ty) && g.lx() > 0.99f);
        g.cancel();

        // 6. The overall Size multiplies the control's own size.
        TouchPad small = new TouchPad();
        small.setLayoutText(text);
        small.layout(w, h, 60, 70);
        check("overall Size x own size: 60% x 1.3", near(halfW(small, "LSTICK"),
                0.135f * small.unit() * small.sizeUsed() / 100f * 1.3f, 0.6f));

        // 7. An old file (the face buttons as one: the same offset and SIZE for all four) loads to the same places.
        TouchPad old = new TouchPad();
        old.setLayoutText("wwe2k14 touch layout 1\nA 0.1000 0.0500\nB 0.1000 0.0500\nX 0.1000 0.0500\nY 0.1000 0.0500\n"
                + "SIZE A 1.5000\nSIZE B 1.5000\nSIZE X 1.5000\nSIZE Y 1.5000\nLSTICK 0.1000 0.0000\n");
        old.layout(w, h, size, 70);
        check("old layout: the face cluster lands where it did, each at the saved size",
                near(old.centre(TouchPad.A)[0], a0[0] + 0.1f * H, 0.5f) && near(old.centre(TouchPad.Y)[1], y0[1] + 0.05f * H, 0.5f)
                && old.controlSize(TouchPad.A) == 1.5f && old.controlSize(TouchPad.Y) == 1.5f
                && old.controlAlpha(TouchPad.A) == -1f && old.controlShown(TouchPad.A));
        check("broken keyword lines are skipped", brokenLines(w, h, size));

        // 8. The panel flips to the top for a low control, and back for a high one.
        TouchPad f = new TouchPad();
        f.layout(w, h, size, 70);
        f.startEdit();
        float[] l3 = f.centre(TouchPad.L3);
        tap(f, 0, l3[0], l3[1]);
        float[] topPanel = f.panelBox();
        check("panel: L3 low on the screen, the panel at the top", f.selectedControl() == TouchPad.L3
                && topPanel != null && topPanel[3] < h / 2);
        tap(f, 0, w / 2f, h * 0.55f);  // empty middle: deselect
        float[] lt = f.centre(TouchPad.LT);
        tap(f, 0, lt[0], lt[1]);
        float[] bottomPanel = f.panelBox();
        check("panel: LT high on the screen, the panel at the bottom", f.selectedControl() == TouchPad.LT
                && bottomPanel != null && bottomPanel[1] > h / 2);
        f.endEdit(false);

        // 9. The switches: Shown hides in a game (not drawn, not touched), Sticky holds on a tap, Snap grids the drag.
        TouchPad s = new TouchPad();
        s.layout(w, h, size, 70);
        s.startEdit();
        float[] lb = s.centre(TouchPad.LB);
        tap(s, 0, lb[0], lb[1]);
        tapBox(s, s.toggleBox(TouchPad.TOGGLE_SHOWN));
        check("switches: Shown off hides LB", !s.controlShown(TouchPad.LB) && s.moved());
        check("switches: a hidden control leaves shownBoxes, stays in boxes",
                s.shownBoxes().size() == s.boxes().size() - 1);
        Record inEditor = new Record();
        s.draw(inEditor);
        check("switches: the editor still draws the hidden control (faded)", inEditor.texts.containsKey("LB"));
        tapBox(s, s.toggleBox(TouchPad.TOGGLE_STICKY));
        tapBox(s, s.toggleBox(TouchPad.TOGGLE_SNAP));
        check("switches: Sticky and Snap on", s.controlSticky(TouchPad.LB) && s.controlSnap(TouchPad.LB));
        // Dragged with snap: the centre lands on the 0.05-unit grid.
        s.editDown(0, lb[0], lb[1]);
        s.editMove(0, lb[0] + 0.073f * H, lb[1] + 0.031f * H);
        s.editUp(0, lb[0] + 0.073f * H, lb[1] + 0.031f * H);
        float[] lbSnap = s.centre(TouchPad.LB);
        float grid = 0.05f * H;
        check("switches: a snapped drag lands the centre on the grid",
                near(lbSnap[0] / grid, Math.round(lbSnap[0] / grid), 0.01f)
                        && near(lbSnap[1] / grid, Math.round(lbSnap[1] / grid), 0.01f));
        float[] doneS = s.editButtonCentre(TouchPad.EDIT_DONE);
        tap(s, 0, doneS[0], doneS[1]);
        s.endEdit(true);
        String sText = s.layoutText();
        check("saved: HIDE / STICKY / SNAP lines written", sText.contains("\nHIDE LB 1\n")
                && sText.contains("\nSTICKY LB 1\n") && sText.contains("\nSNAP LB 1\n"));
        Record inGame = new Record();
        s.draw(inGame);
        check("game: a hidden control is not drawn", !inGame.texts.containsKey("LB") && inGame.texts.containsKey("LT"));
        check("game: a hidden control is not touched", !s.down(0, lbSnap[0], lbSnap[1]) && s.buttons() == 0);
        s.cancel();

        // Sticky in a game: tap holds, tap lets go; cancel and the editor let go too. Triggers included.
        TouchPad st = new TouchPad();
        st.setLayoutText("wwe2k14 touch layout 1\nSTICKY LB 1\nSTICKY RT 1\n");
        st.layout(w, h, size, 70);
        float[] lbSt = st.centre(TouchPad.LB), rtSt = st.centre(TouchPad.RT);
        st.down(0, lbSt[0], lbSt[1]);
        st.up(0);
        check("sticky: a tap holds LB after the finger lifts", (st.buttons() & (1 << TouchPad.LB)) != 0);
        st.down(0, rtSt[0], rtSt[1]);
        st.up(0);
        check("sticky: a tap holds RT too", st.rt() == 1f && (st.buttons() & (1 << TouchPad.LB)) != 0);
        st.down(0, lbSt[0], lbSt[1]);
        st.up(0);
        check("sticky: the next tap lets LB go, RT stays", (st.buttons() & (1 << TouchPad.LB)) == 0 && st.rt() == 1f);
        st.cancel();
        check("sticky: cancel lets everything go", st.rt() == 0f && st.buttons() == 0);
        st.down(0, rtSt[0], rtSt[1]);
        st.up(0);
        st.startEdit();
        check("sticky: opening the editor lets go", st.rt() == 0f);
        st.endEdit(false);
        check("sticky: the sticks refuse it", !st.controlSticky(TouchPad.LSTICK));
        st.setControlSticky(TouchPad.LSTICK, true);
        check("sticky: setting it on a stick does nothing", !st.controlSticky(TouchPad.LSTICK));

        // 10. Pinch: two fingers on one control resize it by their spread; lifting one hands the drag over cleanly.
        TouchPad p = new TouchPad();
        p.layout(w, h, size, 70);
        p.startEdit();
        float[] pa = p.centre(TouchPad.A);
        p.editDown(0, pa[0] - 0.02f * H, pa[1]);
        p.editDown(1, pa[0] + 0.02f * H, pa[1]);
        p.editMove(0, pa[0] - 0.03f * H, pa[1]);
        p.editMove(1, pa[0] + 0.03f * H, pa[1]);  // spread 0.04 -> 0.06 units: 1.5 x
        check("pinch: spreading the fingers grows the control", near(p.controlSize(TouchPad.A), 1.5f, 0.02f)
                && p.controlSize(TouchPad.B) == 1f && p.selectedControl() == TouchPad.A);
        p.editMove(0, pa[0] - 0.02f * H, pa[1]);
        p.editMove(1, pa[0] + 0.02f * H, pa[1]);
        check("pinch: closing them back restores the size and the place", near(p.controlSize(TouchPad.A), 1f, 0.02f)
                && near(p.centre(TouchPad.A)[0], pa[0], 1) && !p.moved());
        p.editMove(0, pa[0] - 0.2f * H, pa[1]);
        p.editMove(1, pa[0] + 0.2f * H, pa[1]);
        check("pinch: held at 200%", p.controlSize(TouchPad.A) == 2f);
        p.editUp(1, pa[0] + 0.2f * H, pa[1]);
        float[] paBig = p.centre(TouchPad.A);
        p.editMove(0, pa[0] - 0.2f * H - 0.05f * H, pa[1]);
        check("pinch: the finger that stays drags without a jump",
                near(p.centre(TouchPad.A)[0], paBig[0] - 0.05f * H, 1));
        p.editUp(0, 0, 0);
        p.endEdit(false);

        // 11. (S114 review, kept) A slide to 200% and back keeps the control where it was: RT at 200% crosses the right
        // edge and is held on the screen meanwhile, but that hold is not kept when it shrinks again in the same slide.
        TouchPad q = new TouchPad();
        q.layout(w, h, size, 70);
        float[] rt0 = q.centre(TouchPad.RT);
        q.startEdit();
        tap(q, 0, rt0[0], rt0[1]);
        float[] qTrack = q.sizeTrack();
        float knob100 = qTrack[0] + (qTrack[2] - qTrack[0]) * TouchSizeSlider.tFromK(1f);
        q.editDown(0, knob100, qTrack[1]);
        q.editMove(0, qTrack[2] + 10 * H, qTrack[1]);  // far past the right end: 200%
        boolean held = q.controlSize(TouchPad.RT) == 2f && q.centre(TouchPad.RT)[0] < rt0[0] - 1;
        q.editMove(0, knob100, qTrack[1]);
        q.editUp(0, knob100, qTrack[1]);
        float[] rt1 = q.centre(TouchPad.RT);
        check("panel: RT slid to 200% (held on the screen) and back to 100% is where it was, not moved", held
                && q.controlSize(TouchPad.RT) == 1f && near(rt1[0], rt0[0], 0.5f) && near(rt1[1], rt0[1], 0.5f)
                && !q.moved());
        q.endEdit(false);

        // 12. The slider's finger keeps sizing the control it grabbed while another finger selects another one.
        TouchPad m = new TouchPad();
        m.layout(w, h, size, 70);
        float[] lc = m.centre(TouchPad.LSTICK), dc = m.centre(TouchPad.DPAD);
        m.startEdit();
        tap(m, 0, lc[0], lc[1]);
        float[] mTrack = m.sizeTrack();
        float mKnob = mTrack[0] + (mTrack[2] - mTrack[0]) * TouchSizeSlider.tFromK(1f);
        m.editDown(0, mKnob, mTrack[1]);
        m.editDown(1, dc[0], dc[1]);  // a second finger on the d-pad (it becomes the selected control)
        float mKnob15 = mTrack[0] + (mTrack[2] - mTrack[0]) * TouchSizeSlider.tFromK(1.5f);
        m.editMove(0, mKnob15, mTrack[1]);
        check("panel: the slider's finger sizes the control it grabbed, not one another finger selected since",
                near(m.controlSize(TouchPad.LSTICK), 1.5f, 1e-3f) && m.controlSize(TouchPad.DPAD) == 1f);
        m.editUp(0, mKnob15, mTrack[1]);
        m.editUp(1, dc[0], dc[1]);
        m.endEdit(false);

        // 13. RESET THIS resets the selected control alone; with nothing selected it does nothing. RESET ALL clears
        // everything and puts the panel away. CANCEL puts every setting back.
        TouchPad r = new TouchPad();
        r.layout(w, h, size, 70);
        r.startEdit();
        float[] resetThis = r.editButtonCentre(TouchPad.EDIT_RESET_THIS);
        check("reset this: nothing selected, the tap does nothing",
                tap(r, 0, resetThis[0], resetThis[1]) == TouchPad.EDIT_NONE && !r.moved());
        float[] rlb = r.centre(TouchPad.LB);
        r.editDown(0, rlb[0], rlb[1]);
        r.editMove(0, rlb[0] + 0.1f * H, rlb[1]);
        r.editUp(0, rlb[0] + 0.1f * H, rlb[1]);
        r.setControlSize(TouchPad.LB, 1.4f);
        r.setControlAlpha(TouchPad.LB, 0.3f);
        r.setControlShown(TouchPad.LB, false);
        r.setControlSticky(TouchPad.LB, true);
        r.setControlSnap(TouchPad.LB, true);
        r.setControlSize(TouchPad.RB, 1.4f);
        check("reset this: the tap reports itself",
                tap(r, 0, resetThis[0], resetThis[1]) == TouchPad.EDIT_RESET_THIS);
        check("reset this: LB back to its defaults, RB untouched, LB still selected",
                near(r.centre(TouchPad.LB)[0], rlb[0], 0.5f) && r.controlSize(TouchPad.LB) == 1f
                && r.controlAlpha(TouchPad.LB) == -1f && r.controlShown(TouchPad.LB)
                && !r.controlSticky(TouchPad.LB) && !r.controlSnap(TouchPad.LB)
                && r.controlSize(TouchPad.RB) == 1.4f && r.selectedControl() == TouchPad.LB);
        float[] resetAll = r.editButtonCentre(TouchPad.EDIT_RESET_ALL);
        check("reset all: the tap reports itself and clears everything",
                tap(r, 0, resetAll[0], resetAll[1]) == TouchPad.EDIT_RESET_ALL && !r.moved()
                && r.selectedControl() == -1 && r.panelBox() == null
                && r.layoutText().equals("wwe2k14 touch layout 1\n"));
        r.endEdit(true);

        TouchPad c = new TouchPad();
        c.setLayoutText("wwe2k14 touch layout 1\nLB 0.1000 0.0000\nSIZE LB 1.3000\nALPHA LB 0.4000\nHIDE RB 1\nSTICKY LB 1\nSNAP LB 1\n");
        c.layout(w, h, size, 70);
        c.startEdit();
        c.resetLayout();
        c.setControlAlpha(TouchPad.RT, 0.2f);
        c.endEdit(false);
        check("editor: CANCEL puts every setting back", c.controlSize(TouchPad.LB) == 1.3f
                && c.controlAlpha(TouchPad.LB) == 0.4f && !c.controlShown(TouchPad.RB)
                && c.controlSticky(TouchPad.LB) && c.controlSnap(TouchPad.LB) && c.controlAlpha(TouchPad.RT) == -1f
                && c.moved());

        // 14. A control's own opacity reaches the drawing; in the editor a faint one is floored so it can be found.
        TouchPad o = new TouchPad();
        o.layout(w, h, size, 70);
        o.setControlAlpha(TouchPad.LB, 0.2f);
        Record game = new Record();
        o.draw(game);
        int lbAlpha = (game.texts.get("LB") >>> 24) & 0xFF, ltAlpha = (game.texts.get("LT") >>> 24) & 0xFF;
        check("opacity: LB drawn at its own 20%, LT at the launcher's 70%",
                near(lbAlpha, 0.2f * 0xE6, 2) && near(ltAlpha, 0.7f * 0xE6, 2));
        o.startEdit();
        Record editor = new Record();
        o.draw(editor);
        int lbEditor = (editor.texts.get("LB") >>> 24) & 0xFF;
        check("opacity: in the editor LB is floored at 28% so it can be found", near(lbEditor, 0.28f * 0xE6, 2));
        o.endEdit(false);

        // 15. S141 (button style): PlayStation shapes in place of the Xbox letters, same layout, same saved file.
        TouchPad ps = new TouchPad();
        ps.layout(w, h, size, 70);
        check("style: Xbox is the default", ps.buttonStyle() == TouchPad.BUTTON_STYLE_XBOX);
        ps.setButtonStyle(7);
        check("style: out of range reads as Xbox", ps.buttonStyle() == TouchPad.BUTTON_STYLE_XBOX);
        ps.startEdit();
        float[] fa0 = ps.centre(TouchPad.A);
        ps.editDown(0, fa0[0], fa0[1]);
        ps.editMove(0, fa0[0] + 0.05f * ps.unit(), fa0[1]);
        ps.endEdit(true);
        String xboxLayout = ps.layoutText();
        check("style: moving a face button writes its Xbox name, and only its own line",
                xboxLayout.contains("\nA ") && !xboxLayout.contains("\nB ") && !xboxLayout.contains("\nY "));
        ps.setButtonStyle(TouchPad.BUTTON_STYLE_PLAYSTATION);
        check("style: the saved layout is the same in PlayStation style", ps.layoutText().equals(xboxLayout));
        TouchPad xb = new TouchPad();
        xb.setLayoutText(xboxLayout);
        xb.layout(w, h, size, 70);
        boolean sameBoxes = true;
        for (Object[] ob : xb.boxes()) {
            float[] qb = box(ps, (String) ob[0]);
            float[] pb = (float[]) ob[1];
            sameBoxes &= qb != null && qb[0] == pb[0] && qb[1] == pb[1] && qb[2] == pb[2] && qb[3] == pb[3];
        }
        check("style: every control sits in the same place in PlayStation style", sameBoxes);
        Record rx = new Record();
        xb.draw(rx);
        check("style: Xbox draws the face letters A B X Y and the shoulder labels", rx.texts.containsKey("A")
                && rx.texts.containsKey("B") && rx.texts.containsKey("X") && rx.texts.containsKey("Y")
                && rx.texts.containsKey("LT") && rx.texts.containsKey("LB") && rx.texts.containsKey("RT")
                && rx.texts.containsKey("RB"));
        Record rp = new Record();
        ps.draw(rp);
        check("style: PlayStation draws no Xbox face or shoulder letters",
                !rp.texts.containsKey("A") && !rp.texts.containsKey("B") && !rp.texts.containsKey("X")
                && !rp.texts.containsKey("Y") && !rp.texts.containsKey("LT") && !rp.texts.containsKey("LB")
                && !rp.texts.containsKey("RT") && !rp.texts.containsKey("RB"));
        check("style: PlayStation draws L1 L2 R1 R2, and VIEW / START / L3 / R3 stay",
                rp.texts.containsKey("L1") && rp.texts.containsKey("L2") && rp.texts.containsKey("R1")
                && rp.texts.containsKey("R2") && rp.texts.containsKey("VIEW") && rp.texts.containsKey("START")
                && rp.texts.containsKey("L3") && rp.texts.containsKey("R3"));
        check("style: PlayStation draws the shapes with lines and a circle (no text glyphs)",
                rp.lines > rx.lines && rp.circles > rx.circles);
        // The editor in PlayStation style and Indonesian draws without throwing, panel and all.
        ps.setIndonesian(true);
        ps.startEdit();
        float[] plt = ps.centre(TouchPad.LT);
        tap(ps, 0, plt[0], plt[1]);
        Count psCount = new Count();
        ps.draw(psCount);
        check("style: the Indonesian PlayStation editor draws with its panel", psCount.n > 0
                && ps.selectedControl() == TouchPad.LT);
        ps.endEdit(false);

        System.out.println(failures == 0 ? "all editor checks passed" : failures + " editor check(s) failed");
        System.exit(failures == 0 ? 0 : 1);
    }

    static boolean brokenLines(int w, int h, int size) {
        TouchPad t = new TouchPad();
        t.setLayoutText("SIZE LSTICK x\nSIZE ZZ 1.5\nSIZE A NaN\nALPHA A x\nALPHA A NaN\nALPHA ZZ 0.5\n"
                + "HIDE ZZ 1\nHIDE A 2\nHIDE A x\nSTICKY LSTICK 1\nSTICKY A x\nSNAP A 7\n");
        t.layout(w, h, size, 70);
        return !t.moved() && t.controlSize(TouchPad.LSTICK) == 1f && t.controlSize(TouchPad.A) == 1f
                && t.controlAlpha(TouchPad.A) == -1f && t.controlShown(TouchPad.A)
                && !t.controlSticky(TouchPad.LSTICK) && !t.controlSnap(TouchPad.A);
    }
}
