// S114 lane PADSIZE + S146 (the button editor) + S159 (the centre card and combos): the per-control settings of
// the touch controls on the PC (TouchSizeSlider.java, TouchPad.java): the size slider's maths, the selected
// control's card in the middle of the screen (size and opacity sliders with steppers, Shown / Sticky / Snap rows,
// the card never covering the selected control and fading out of the touch path while it is dragged), pinch to
// resize, reset this / reset all behind their confirmations, the face buttons moving and sizing on their own,
// sticky holds and hidden controls in a game, combo pills (made in the picker, pressed together, sticky, hidden,
// saved on a line an old build skips, put back by Cancel), and the saved layout (round trip, old files read the
// same, new keyword lines an old build skips, broken lines skipped).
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
    static float padOf(TouchPad t) { return 0.1f * t.unit(); }  // inside the card's right edge, on the percent figure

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
        check("editor: nothing selected at the start, the teaching card up", e.panelBox() == null
                && e.selectedControl() == -1 && e.cardBox() != null);
        tap(e, 0, ls0[0], ls0[1]);
        float[] panel = e.panelBox();
        float[] lsBox = box(e, "LSTICK");
        check("editor: a tap on the left stick selects it and opens its card in the middle, clear of the stick",
                e.selectedControl() == TouchPad.LSTICK && panel != null
                && near((panel[0] + panel[2]) / 2, w / 2f, 1) && panel[1] >= 0 && panel[3] <= h
                && !(panel[0] < lsBox[2] && lsBox[0] < panel[2] && panel[1] < lsBox[3] && lsBox[1] < panel[3]));
        check("editor: the stick offers no Sticky switch", e.toggleBox(TouchPad.TOGGLE_STICKY) == null
                && e.toggleBox(TouchPad.TOGGLE_SHOWN) != null && e.toggleBox(TouchPad.TOGGLE_SNAP) != null);
        Count cnt = new Count();
        e.draw(cnt);
        check("editor: draws with the panel showing", cnt.n > 0);
        tap(e, 0, w / 2f, 0.02f * H);  // empty ground above View / Start, clear of the card
        check("editor: a tap on nothing puts the card away", e.panelBox() == null && e.selectedControl() == -1);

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

        // 8. The card stays in the middle for a low control and a high one alike, covering neither (S159: the old
        // strip flipped top / bottom and covered the whole edge row).
        TouchPad f = new TouchPad();
        f.layout(w, h, size, 70);
        f.startEdit();
        float[] l3 = f.centre(TouchPad.L3);
        tap(f, 0, l3[0], l3[1]);
        float[] l3Panel = f.panelBox(), l3Box = box(f, "L3");
        check("card: L3 low on the screen, the card in the middle and clear of it",
                f.selectedControl() == TouchPad.L3 && l3Panel != null
                && near((l3Panel[0] + l3Panel[2]) / 2, w / 2f, 1)
                && !(l3Panel[0] < l3Box[2] && l3Box[0] < l3Panel[2] && l3Panel[1] < l3Box[3] && l3Box[1] < l3Panel[3]));
        tap(f, 0, w / 2f, 0.02f * H);  // empty ground: deselect
        float[] lt = f.centre(TouchPad.LT);
        tap(f, 0, lt[0], lt[1]);
        float[] ltPanel = f.panelBox(), ltBox = box(f, "LT");
        check("card: LT high on the screen, the card in the middle and clear of it",
                f.selectedControl() == TouchPad.LT && ltPanel != null
                && near((ltPanel[0] + ltPanel[2]) / 2, w / 2f, 1)
                && !(ltPanel[0] < ltBox[2] && ltBox[0] < ltPanel[2] && ltPanel[1] < ltBox[3] && ltBox[1] < ltPanel[3]));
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
        resetThis = r.editButtonCentre(TouchPad.EDIT_RESET_THIS);  // the footer button, now LB is selected
        check("reset this: the tap reports itself",
                tap(r, 0, resetThis[0], resetThis[1]) == TouchPad.EDIT_RESET_THIS);
        check("reset this: LB back to its defaults, RB untouched, LB still selected",
                near(r.centre(TouchPad.LB)[0], rlb[0], 0.5f) && r.controlSize(TouchPad.LB) == 1f
                && r.controlAlpha(TouchPad.LB) == -1f && r.controlShown(TouchPad.LB)
                && !r.controlSticky(TouchPad.LB) && !r.controlSnap(TouchPad.LB)
                && r.controlSize(TouchPad.RB) == 1.4f && r.selectedControl() == TouchPad.LB);
        tap(r, 0, w / 2f, 0.02f * H);  // deselect: Reset all lives on the teaching card, away from Done
        float[] resetAll = r.editButtonCentre(TouchPad.EDIT_RESET_ALL);
        check("reset all: the first tap only asks",
                tap(r, 0, resetAll[0], resetAll[1]) == TouchPad.EDIT_NONE && r.confirmOpen() && r.moved());
        float[] confirmReset = r.editButtonCentre(TouchPad.EDIT_RESET_ALL);  // the confirming button now
        check("reset all: the confirming tap reports itself and clears everything",
                tap(r, 0, confirmReset[0], confirmReset[1]) == TouchPad.EDIT_RESET_ALL && !r.moved()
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
        Record psWords = new Record();
        ps.draw(psWords);
        check("style: the Indonesian card says Ukuran / Opasitas / Ditampilkan / Tetap tertekan / Batal / Selesai",
                psWords.texts.containsKey("Ukuran") && psWords.texts.containsKey("Opasitas")
                && psWords.texts.containsKey("Ditampilkan") && psWords.texts.containsKey("Tetap tertekan")
                && psWords.texts.containsKey("Batal") && psWords.texts.containsKey("Selesai")
                && psWords.texts.containsKey("Atur ulang ini") && !psWords.texts.containsKey("Size")
                && !psWords.texts.containsKey("Done"));
        ps.endEdit(false);


        // 16. S159 combos: made in the picker, pressed together in a game, saved on one eight-field line.
        TouchPad cb = new TouchPad();
        cb.setIndonesian(true);
        cb.setButtonStyle(TouchPad.BUTTON_STYLE_PLAYSTATION);
        cb.layout(w, h, size, 70);
        cb.startEdit();
        check("combo: Add combo is on the teaching card", cb.addComboBox() != null && cb.comboCount() == 0);
        tapBox(cb, cb.addComboBox());
        check("combo: the picker opens", cb.pickerOpen());
        Record pickerWords = new Record();
        cb.draw(pickerWords);
        check("combo: the Indonesian PlayStation picker names L2 / Segitiga / Kotak / D-Atas / Buat combo",
                pickerWords.texts.containsKey("Tambah combo") && pickerWords.texts.containsKey("L2")
                && pickerWords.texts.containsKey("Segitiga") && pickerWords.texts.containsKey("Kotak")
                && pickerWords.texts.containsKey("D-Atas") && pickerWords.texts.containsKey("Buat combo"));
        tapBox(cb, cb.chipBox(0));  // LT (L2)
        float[] createBox = cb.comboPickerCreateBox();
        float[] createCentre = centreOf(createBox);
        tap(cb, 0, createCentre[0], createCentre[1]);
        check("combo: one button is not a combo yet", cb.pickerOpen() && cb.comboCount() == 0);
        tapBox(cb, cb.chipBox(5));  // X (Kotak)
        tapBox(cb, cb.comboPickerCreateBox());
        check("combo: L2 + Kotak made, selected, picker closed", !cb.pickerOpen() && cb.comboCount() == 1
                && cb.selectedControl() == TouchPad.COMBO1);
        check("editor evidence: making it queues one line, in saved Xbox names (S166)",
                cb.drainEditorEvents().equals(java.util.List.of("combo created COMBO1 members=LT+X combos=1"))
                && cb.drainEditorEvents().isEmpty());
        Record comboWords = new Record();
        cb.draw(comboWords);
        check("combo: its card says Combo 1, Isi: L2 + Kotak, Ubah, Hapus",
                comboWords.texts.containsKey("Combo 1") && comboWords.texts.containsKey("Isi:")
                && comboWords.texts.containsKey("L2 + Kotak") && comboWords.texts.containsKey("Ubah")
                && comboWords.texts.containsKey("Hapus"));
        String cbText = cb.layoutText();
        String comboLine = null;
        for (String line : cbText.split("\n")) if (line.startsWith("COMBO ")) comboLine = line;
        check("combo: saved as one eight-field COMBO line naming LT,X (an old build skips it whole)",
                comboLine != null && comboLine.split("\\s+").length == 8 && comboLine.endsWith(" LT,X")
                && cb.moved());
        float[] cbCentre = cb.centre(TouchPad.COMBO1);
        float[] cbBox = box(cb, "COMBO1"), cbPanel = cb.panelBox();
        check("combo: the pill is wider than tall and the card does not cover it",
                cbBox[2] - cbBox[0] > cbBox[3] - cbBox[1]
                && !(cbPanel[0] < cbBox[2] && cbBox[0] < cbPanel[2] && cbPanel[1] < cbBox[3] && cbBox[1] < cbPanel[3]));
        tap(cb, 0, cb.editButtonCentre(TouchPad.EDIT_DONE)[0], cb.editButtonCentre(TouchPad.EDIT_DONE)[1]);
        cb.endEdit(true);
        check("combo: one tap presses LT and X together, nothing else",
                cb.down(0, cbCentre[0], cbCentre[1]) && cb.lt() == 1f && cb.buttons() == (1 << TouchPad.X));
        cb.move(0, cbCentre[0] + 2 * H, cbCentre[1]);
        check("combo: sliding off lets both go", cb.lt() == 0f && cb.buttons() == 0);
        cb.up(0);
        TouchPad cbBack = new TouchPad();
        cbBack.setLayoutText(cbText);
        cbBack.layout(w, h, size, 70);
        float[] cbBackCentre = cbBack.centre(TouchPad.COMBO1);
        check("combo: the saved line reads back to the same pill, and a combo alone counts as moved",
                cbBack.comboCount() == 1 && cbBack.moved() && near(cbBackCentre[0], cbCentre[0], 1)
                && near(cbBackCentre[1], cbCentre[1], 1)
                && cbBack.down(0, cbBackCentre[0], cbBackCentre[1]) && cbBack.lt() == 1f
                && cbBack.buttons() == (1 << TouchPad.X));
        cbBack.cancel();

        // Triggers together, and button bits without touching R3 (the 1 << combo-id trap).
        TouchPad trig = new TouchPad();
        trig.setLayoutText("wwe2k14 touch layout 1\nCOMBO COMBO1 1.1000 0.4000 1.0000 -1 1 LT,RT\n"
                + "COMBO COMBO2 1.1000 0.6500 1.0000 -1 1 LB,RB\n");
        trig.layout(w, h, size, 70);
        float[] trigCentre = trig.centre(TouchPad.COMBO1);
        float[] bitsCentre = trig.centre(TouchPad.COMBO1 + 1);
        check("combo: LT+RT lights both triggers and no button bit",
                trig.down(0, trigCentre[0], trigCentre[1]) && trig.lt() == 1f && trig.rt() == 1f
                && trig.buttons() == 0);
        trig.up(0);
        check("combo: LB+RB lights exactly those bits (R3 stays clear)",
                trig.down(0, bitsCentre[0], bitsCentre[1])
                && trig.buttons() == ((1 << TouchPad.LB) | (1 << TouchPad.RB)));
        trig.cancel();
        check("combo: the fit ignores combos (Size is not shrunk by a parked pill)", trig.sizeUsed() == size);

        // Sticky and hidden combos behave like any other control.
        TouchPad sc = new TouchPad();
        sc.setLayoutText("wwe2k14 touch layout 1\nCOMBO COMBO1 1.1000 0.4000 1.2000 0.5000 7 LT,X\n"
                + "COMBO COMBO2 1.1000 0.6500 1.0000 -1 0 LB,RB\n");
        sc.layout(w, h, size, 70);
        float[] scCentre = sc.centre(TouchPad.COMBO1);
        float[] hiddenCentre = sc.centre(TouchPad.COMBO1 + 1);
        check("combo: size, opacity, sticky and snap read back from the line",
                near(sc.controlSize(TouchPad.COMBO1), 1.2f, 1e-3f)
                && near(sc.controlAlpha(TouchPad.COMBO1), 0.5f, 1e-3f)
                && sc.controlSticky(TouchPad.COMBO1) && sc.controlSnap(TouchPad.COMBO1));
        sc.down(0, scCentre[0], scCentre[1]);
        sc.up(0);
        check("combo: a sticky tap holds both members", sc.lt() == 1f && sc.buttons() == (1 << TouchPad.X));
        sc.down(0, scCentre[0], scCentre[1]);
        sc.up(0);
        check("combo: the next tap lets them go", sc.lt() == 0f && sc.buttons() == 0);
        check("combo: a hidden combo is not touched and leaves shownBoxes",
                !sc.down(0, hiddenCentre[0], hiddenCentre[1]) && sc.buttons() == 0
                && sc.shownBoxes().size() == sc.boxes().size() - 1);
        sc.cancel();

        // Cancel puts the combo list back: one added in the editor goes, one deleted returns.
        TouchPad cc = new TouchPad();
        cc.setLayoutText("wwe2k14 touch layout 1\nCOMBO COMBO1 1.1000 0.4000 1.0000 -1 1 LT,X\n");
        cc.layout(w, h, size, 70);
        cc.startEdit();
        tapBox(cc, cc.addComboBox());
        tapBox(cc, cc.chipBox(1));  // LB
        tapBox(cc, cc.chipBox(2));  // RB
        tapBox(cc, cc.comboPickerCreateBox());
        check("combo: a second combo joins the first", cc.comboCount() == 2);
        check("editor evidence: the second combo queues its line with the new count (S166)",
                cc.drainEditorEvents().equals(java.util.List.of("combo created COMBO2 members=LB+RB combos=2")));
        cc.endEdit(false);
        check("combo: Cancel takes the added combo away again", cc.comboCount() == 1
                && cc.layoutText().contains(" LT,X"));
        cc.startEdit();
        float[] ccCentre = cc.centre(TouchPad.COMBO1);
        tap(cc, 0, ccCentre[0], ccCentre[1]);
        tapBox(cc, cc.selectedComboButtonBox(true));  // Hapus / Delete: asks first
        check("combo: Delete asks first", cc.confirmOpen() && cc.comboCount() == 1);
        tap(cc, 0, w / 2f + 0.22f * H, h / 2f + 0.1025f * H);  // the confirmation's confirming button
        check("combo: confirmed, the combo is gone", cc.comboCount() == 0 && cc.selectedControl() == -1);
        check("editor evidence: deleting queues its line with the label it had (S166)",
                cc.drainEditorEvents().equals(java.util.List.of("combo deleted COMBO1 members=LT+X combos=0")));
        cc.endEdit(false);
        check("combo: Cancel brings the deleted combo back", cc.comboCount() == 1
                && cc.layoutText().contains(" LT,X"));
        cc.startEdit();
        tapBox(cc, cc.addComboBox());
        tapBox(cc, cc.chipBox(0));  // LT again
        tapBox(cc, cc.chipBox(5));  // X again: the same combo as COMBO1
        tapBox(cc, cc.comboPickerCreateBox());
        check("combo: the same members twice are refused", cc.pickerOpen() && cc.comboCount() == 1);
        check("combo: Back closes the picker, then asks about the unsaved nothing",
                cc.requestCancel() && !cc.pickerOpen() && !cc.editorDirty() && !cc.requestCancel());
        cc.endEdit(false);

        // Four is the limit; broken combo lines are skipped whole.
        TouchPad four = new TouchPad();
        four.setLayoutText("wwe2k14 touch layout 1\nCOMBO COMBO1 0.3000 0.4000 1.0000 -1 1 LT,X\n"
                + "COMBO COMBO2 0.6000 0.4000 1.0000 -1 1 LB,RB\n"
                + "COMBO COMBO3 0.9000 0.4000 1.0000 -1 1 A,B\n"
                + "COMBO COMBO4 1.2000 0.4000 1.0000 -1 1 L3,R3\n");
        four.layout(w, h, size, 70);
        four.startEdit();
        check("combo: four made, Add combo is no longer offered", four.comboCount() == 4
                && four.addComboBox() == null);
        Record fourWords = new Record();
        four.draw(fourWords);
        check("combo: the teaching card says why", fourWords.texts.containsKey(
                "Up to 4 combos - delete one to add another."));
        float[] fourReset = four.editButtonCentre(TouchPad.EDIT_RESET_ALL);
        tap(four, 0, fourReset[0], fourReset[1]);
        float[] fourConfirm = four.editButtonCentre(TouchPad.EDIT_RESET_ALL);
        tap(four, 0, fourConfirm[0], fourConfirm[1]);
        check("combo: Reset all deletes the combos too", four.comboCount() == 0 && !four.moved());
        check("editor evidence: Reset all queues one line for the combos it deleted (S166)",
                four.drainEditorEvents().equals(java.util.List.of("combos deleted by reset all: 4, combos now 0")));
        four.endEdit(true);
        TouchPad broken = new TouchPad();
        broken.setLayoutText("COMBO COMBO1 1.0 0.4 1.0 -1 1 LT,ZZ\n"
                + "COMBO COMBO2 1.0 0.4 1.0 -1 1 LT\n"
                + "COMBO COMBO3 1.0 0.4 1.0 -1 1 LT,LT\n"
                + "COMBO COMBO5 1.0 0.4 1.0 -1 1 LT,X\n"
                + "COMBO COMBO4 NaN 0.4 1.0 -1 1 LT,X\n"
                + "COMBO COMBO4 1.0 0.4 1.0 -1 1 VIEW,START\n"
                + "COMBO COMBO4 0.5 0.4 1.0 -1 1 A,B\n");
        broken.layout(w, h, size, 70);
        check("combo: broken lines skipped, a VIEW+START line kept, the repeated name skipped",
                broken.comboCount() == 1 && broken.centre(TouchPad.COMBO1 + 3) != null);
        check("editor evidence: reading a saved layout queues nothing (S166)",
                broken.drainEditorEvents().isEmpty());

        // S166: changing a combo's members queues the before and after labels.
        TouchPad chg = new TouchPad();
        chg.setLayoutText("wwe2k14 touch layout 1\nCOMBO COMBO1 1.1000 0.4000 1.0000 -1 1 LT,X\n");
        chg.layout(w, h, size, 70);
        chg.startEdit();
        float[] chgCentre = chg.centre(TouchPad.COMBO1);
        tap(chg, 0, chgCentre[0], chgCentre[1]);
        tapBox(chg, chg.selectedComboButtonBox(false));  // Change: the picker, LT and X already picked
        tapBox(chg, chg.chipBox(5));  // X off
        tapBox(chg, chg.chipBox(7));  // A on
        tapBox(chg, chg.comboPickerCreateBox());
        check("editor evidence: changing a combo queues its old and new members (S166)",
                chg.comboCount() == 1 && chg.layoutText().contains(" LT,A")
                && chg.drainEditorEvents().equals(
                        java.util.List.of("combo changed COMBO1 members=LT+X -> LT+A combos=1")));
        chg.endEdit(false);

        // 17. S159 card behaviour: steppers, the way back to the launcher's opacity, switch rows that flip on
        // the lift, the card fading out of the touch path while dragging, and Cancel asking about changes.
        TouchPad card = new TouchPad();
        card.layout(w, h, size, 70);
        card.startEdit();
        float[] cardA = card.centre(TouchPad.A);
        tap(card, 0, cardA[0], cardA[1]);
        float[] cardTrack = card.sizeTrack();
        tap(card, 0, cardTrack[2] + 0.047f * H, cardTrack[1]);  // the size +
        check("card: the size stepper adds exactly 5%", near(card.controlSize(TouchPad.A), 1.05f, 1e-3f));
        tap(card, 0, cardTrack[0] - 0.047f * H, cardTrack[1]);  // the size -
        check("card: and takes it back off", near(card.controlSize(TouchPad.A), 1f, 1e-3f));
        float[] cardOTrack = card.opacityTrack();
        tap(card, 0, cardOTrack[2] + 0.047f * H, cardOTrack[1]);  // the opacity +
        check("card: the opacity stepper steps from the launcher's 70% to its own 75%",
                near(card.controlAlpha(TouchPad.A), 0.75f, 1e-3f));
        float[] cardBoxNow = card.cardBox();
        tap(card, 0, cardBoxNow[2] - padOf(card), cardOTrack[1] - 0.055f * H);  // the percent figure itself
        check("card: tapping the opacity figure hands it back to the launcher", card.controlAlpha(TouchPad.A) == -1f);
        float[] stickyRow = card.toggleBox(TouchPad.TOGGLE_STICKY);
        float[] stickyCentre = centreOf(stickyRow);
        card.editDown(0, stickyCentre[0], stickyCentre[1]);
        boolean notYet = !card.controlSticky(TouchPad.A);
        card.editUp(0, stickyCentre[0], stickyCentre[1] - 0.2f * H);  // slid off the row
        check("card: a switch row flips on the lift, and sliding off takes it back",
                notYet && !card.controlSticky(TouchPad.A));
        tapBox(card, stickyRow);
        check("card: a tap on the row flips it", card.controlSticky(TouchPad.A));
        // Drag A into the middle: while the finger holds it, the card takes no touches; dropped there, the card
        // steps aside instead of covering it.
        card.editDown(0, cardA[0], cardA[1]);
        card.editMove(0, w / 2f, h / 2f);
        float[] fadedCard = card.cardBox();
        tap(card, 1, (fadedCard[0] + fadedCard[2]) / 2, (fadedCard[1] + fadedCard[3]) / 2);
        check("card: while dragging, a tap on the faded card does nothing",
                card.selectedControl() == TouchPad.A && card.controlSize(TouchPad.A) == 1f);
        card.editUp(0, w / 2f, h / 2f);
        float[] droppedCard = card.cardBox(), droppedA = box(card, "A");
        check("card: dropped in the middle, the card steps aside and does not cover A",
                !(droppedCard[0] < droppedA[2] && droppedA[0] < droppedCard[2]
                        && droppedCard[1] < droppedA[3] && droppedA[1] < droppedCard[3]));
        check("card: the editor knows it is dirty", card.editorDirty());
        float[] cancelCentre = card.editButtonCentre(TouchPad.EDIT_CANCEL);
        check("card: Cancel with changes asks first",
                tap(card, 0, cancelCentre[0], cancelCentre[1]) == TouchPad.EDIT_NONE && card.confirmOpen());
        tap(card, 0, w / 2f - 0.203f * H, h / 2f + 0.1025f * H);  // Keep editing
        check("card: Keep editing stays in the editor, changes intact",
                !card.confirmOpen() && card.editing() && card.editorDirty());
        check("card: Back asks, and Back again closes the question",
                card.requestCancel() && card.confirmOpen() && card.requestCancel() && !card.confirmOpen());
        float[] cancelAgain = card.editButtonCentre(TouchPad.EDIT_CANCEL);
        tap(card, 0, cancelAgain[0], cancelAgain[1]);
        float[] discardCentre = card.editButtonCentre(TouchPad.EDIT_CANCEL);
        check("card: Discard confirms the cancel",
                tap(card, 0, discardCentre[0], discardCentre[1]) == TouchPad.EDIT_CANCEL);
        card.endEdit(false);
        check("card: and the layout is as it was", !card.moved() && near(card.centre(TouchPad.A)[0], cardA[0], 1));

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
