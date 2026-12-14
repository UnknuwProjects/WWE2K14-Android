// wwe2k14 Android port (Session 71, ANDROID_PLAN F1): the touch controls drawn over the game. TouchPad does the layout,
// drawing and touch logic; this view hands it a Canvas and the touches, and sends the pad state to the game library
// (src/android_touch.h: an SDL virtual pad). Shown always, never, or (automatic) only while no controller is
// connected - the launcher's choice; size, opacity and vibrate-on-press come from there too.
//
// Session 74: the controls' places come from touch_layout.txt in the WWE 2K14 folder (TouchPad.layoutText), and
// startEdit() lets the player drag them (in a game: Back -> MOVE TOUCH CONTROLS; from the launcher: TouchEditActivity,
// where the view is standalone: always shown, no game to send the pad to). DONE writes the file, CANCEL leaves it.
//
// S146 (the button editor): the editor itself - the selected control's panel, pinch, per-control opacity / shown /
// sticky / snap - all lives in TouchPad; this view only hands it the touches and the Canvas as before.
//
// S166 (editor evidence): the editor leaves plain lines in logs/touch_editor.txt - opened,
// closed (saved or cancelled), a combo made / changed / deleted, the layout written - because
// Log.i only reaches logcat, which a phone report never carries. The file sits in the logs
// folder and the report zip lists it by name (mobile_main.cpp ShareZip), so the zip the
// player sends proves the editor ran. A few lines per edit, never per frame; a write that
// fails is a Log.w and nothing else, the editor itself is untouched.
//
// S159 (the centre card and combos): still all TouchPad. This view keeps the editor's language in step with the
// launcher / in-game panel choice (it used to read it once, in the constructor, so a change in the panel left the
// editor in the old language), hides the settings gear while editing (it sits over this view and could take the
// tap meant for the card), buzzes for a trigger or combo press too, and lets Back ask before discarding.
package com.unknuw.wwe2k14.unofficial;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.hardware.input.InputManager;
import android.os.Handler;
import android.os.Looper;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.util.Log;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.View;

import java.io.File;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

public class TouchOverlay extends View implements InputManager.InputDeviceListener {
    private static final String TAG = "wwe2k14";
    public static final int MODE_AUTO = 0, MODE_ALWAYS = 1, MODE_OFF = 2;

    // libmain.so (src/android_touch.h). nativeSetActive is false until the game's input system has started SDL's
    // joysticks; the view tries again until it takes.
    static native boolean nativeSetActive(boolean on);
    // Session 95 (LADDER): real pads the game's input driver opened (-1 = not known yet).
    static native int nativeRealPads();
    static native void nativeUpdate(int buttons, float lx, float ly, float rx, float ry, float lt, float rt);
    // Lane 292 (the music picker, src/music_picker_ui.cpp): true while the game's own list is on the screen. The on-screen buttons hide
    // then so the touches reach the picker (rows, play buttons, CANCEL, drag to scroll); they come back when it closes.
    static native boolean nativePickerOpen();
    // Lane 297b: true only when the game was started with custom music on (the picker can exist at all); one flag lookup per pass.
    static native boolean nativePickerPossible();
    // v0.6.0 (the in-game settings panel, src/launcher_mobile/ingame_panel.h): true while the panel is open (the
    // pad hides then, the music-picker contract), and the gear button's toggle. A library without the panel (or the
    // standalone editor) never hides and never toggles.
    static native boolean nativePanelOpen();
    static native void nativePanelToggle();
    // The performance overlay (src/perf_overlay.h): true when this touch starts on the bar while it is
    // draggable (unpinned), so the pad lets it fall through to the game surface and the bar can be dragged.
    // x, y are this view's physical pixels and viewW, viewH its size; the native side scales them to the
    // overlay's display pixels, which are not the same (on the user's phone 889.6x400.3 against 2400x1080).
    static native boolean nativeHudHit(float x, float y, float viewW, float viewH);

    static boolean panelOpen() {
        try {
            return nativePanelOpen();
        } catch (UnsatisfiedLinkError e) {
            return false;  // a library without the panel (and the standalone editor): never hides
        }
    }

    static boolean hudHit(float x, float y, float viewW, float viewH) {
        try {
            return nativeHudHit(x, y, viewW, viewH);
        } catch (UnsatisfiedLinkError e) {
            return false;  // a library without the overlay: never lets a touch through
        }
    }

    static void panelToggle() {
        try {
            nativePanelToggle();
        } catch (UnsatisfiedLinkError ignored) {
        }
    }

    private static boolean pickerPossible() {
        try {
            return nativePickerPossible();
        } catch (UnsatisfiedLinkError e) {
            return false;
        }
    }

    private static boolean pickerOpen() {
        try {
            return nativePickerOpen();
        } catch (UnsatisfiedLinkError e) {
            return false;  // a library without the picker (and the standalone editor): never hides
        }
    }

    /** Told when the edit mode ends (saved = DONE, else CANCEL / Back). */
    public interface EditListener { void onEditEnded(boolean saved); }

    private final TouchPad pad = new TouchPad();
    private final int mode, size, opacity;
    private final boolean vibrate, standalone;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final CanvasPainter painter = new CanvasPainter();
    private boolean shown, active, hold;  // hold: hidden only for the music picker or the menu touch (S114 PADVIS), the virtual pad stays attached (neutral)
    private EditListener editListener;
    // S114 PADVIS: the corner icon (src/touch_padvis.h decides what shows); null in the standalone editor. GameActivity adds it above this view.
    private final PadToggle toggle;
    // The in-game panel's button style (src/launcher_mobile/ingame_panel.h): polled with the rest of updateShown,
    // like nativePanelOpen. A library without the panel (or the standalone editor) has no such method: Xbox then.
    static native int nativeButtonStyle();

    private static int buttonStyle() {
        try {
            return nativeButtonStyle();
        } catch (UnsatisfiedLinkError e) {
            return TouchPad.BUTTON_STYLE_XBOX;
        }
    }

    // v0.6.0: the settings gear (top right, same layer as the corner icon); null in the standalone editor. GameActivity adds it above this view.
    private final GearButton gear;
    // S159: the launcher settings file, watched by its stamp so the editor's language follows a change made in
    // the launcher or the in-game panel (both write this file) without reading it on every pass.
    private final File settingsFile;
    private long settingsStamp = Long.MIN_VALUE;

    public TouchOverlay(Context context, int mode, int size, int opacity, boolean vibrate) {
        this(context, mode, size, opacity, vibrate, false, TouchPad.BUTTON_STYLE_XBOX);
    }

    /** standalone: the launcher's editor (always shown, never talks to the game library). */
    public TouchOverlay(Context context, int mode, int size, int opacity, boolean vibrate, boolean standalone) {
        this(context, mode, size, opacity, vibrate, standalone, TouchPad.BUTTON_STYLE_XBOX);
    }

    /** buttonStyle: TouchPad.BUTTON_STYLE_XBOX or BUTTON_STYLE_PLAYSTATION (the look only). */
    public TouchOverlay(Context context, int mode, int size, int opacity, boolean vibrate, boolean standalone,
                        int buttonStyle) {
        super(context);
        this.mode = mode;
        this.size = size;
        this.opacity = opacity;
        this.vibrate = vibrate;
        this.standalone = standalone;
        toggle = standalone ? null : new PadToggle(context, this::onToggleTap);
        gear = standalone ? null : new GearButton(context);
        pad.setLayoutText(readLayout(context));
        pad.setButtonStyle(buttonStyle);
        settingsFile = new File(UserFolder.homeDir(context), "launcher_settings.json");
        syncLanguage(true);  // the editor's words follow the launcher's language
        setFocusable(false);
        setVisibility(GONE);  // updateShown shows it when wanted
        if (!standalone) {
            InputManager im = (InputManager) context.getSystemService(Context.INPUT_SERVICE);
            if (im != null) im.registerInputDeviceListener(this, handler);
        }
        updateShown();
    }

    public void release() {
        if (!standalone) {
            InputManager im = (InputManager) getContext().getSystemService(Context.INPUT_SERVICE);
            if (im != null) im.unregisterInputDeviceListener(this);
        }
        handler.removeCallbacksAndMessages(null);
    }

    // ------------------------------------------------------------------ the saved layout and the edit mode

    /** The saved places (the launcher checks the same file: mobile_main.cpp TouchLayoutPath). */
    static File layoutFile(Context c) {
        return new File(UserFolder.homeDir(c), "touch_layout.txt");
    }
    private static String readLayout(Context c) {
        File f = layoutFile(c);
        if (!f.isFile()) return null;
        try {
            return new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
        } catch (Exception e) {
            Log.w(TAG, "touch controls: cannot read " + f, e);
            return null;
        }
    }
    // S166: one dated line in logs/touch_editor.txt (see the header). The file is capped: past
    // half a megabyte it starts over, since only the recent edits are evidence and the editor
    // is opened rarely. The marker must never break the editor it only describes, so a failure
    // is caught - but S168: never silently. On the test phone the editor ran (screenshot) yet
    // no touch_editor.txt reached the report, and the old code left no trace of why: a failed
    // mkdirs returned without a word and an exception went only to logcat, which a phone
    // report never carries. A failure now also lands in logs/startup.txt (the black box the
    // report zip always carries; GameActivity appends its own Java notes there the same way),
    // with the folder that was tried, so the next report names the cause instead of hiding it.
    private void editorMark(String line) {
        File logs = null;
        try {
            logs = UserFolder.logsDir(getContext());
            if (!logs.isDirectory() && !logs.mkdirs() && !logs.isDirectory())
                throw new java.io.IOException("cannot make the logs folder " + logs);
            File f = new File(logs, "touch_editor.txt");
            boolean fresh = !f.isFile() || f.length() > 512_000;
            String stamp = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(new Date());
            try (FileOutputStream out = new FileOutputStream(f, !fresh)) {
                out.write((stamp + " " + line + "\n").getBytes(StandardCharsets.UTF_8));
                out.flush();
            }
            if (!f.isFile() || f.length() == 0)
                throw new java.io.IOException("the marker file did not appear: " + f);
        } catch (Exception e) {
            Log.w(TAG, "touch controls: cannot write the editor marker in " + logs, e);
            editorMarkFailed(logs, line, e);
        }
    }
    // The failure's own evidence, in the black box (logs/startup.txt) the report zip carries.
    // Best effort like the marker itself: if even this cannot be written, logcat keeps the word.
    private void editorMarkFailed(File logs, String line, Exception cause) {
        try {
            File dir = logs != null ? logs : UserFolder.logsDir(getContext());
            if (!dir.isDirectory() && !dir.mkdirs() && !dir.isDirectory()) return;
            File box = new File(dir, "startup.txt");
            long before = box.lastModified();  // the ladder keys a run on this time (GameActivity.blackBoxNote)
            try (FileOutputStream out = new FileOutputStream(box, true)) {
                // The black box's own shape ("%8.3f  java: ...", GameActivity.blackBoxNote), so the
                // ladder's line reader sees a note, never a step, a quit or a crash word of its own.
                double secs = (android.os.SystemClock.elapsedRealtime()
                        - android.os.Process.getStartElapsedRealtime()) / 1000.0;
                out.write((String.format(Locale.US, "%8.3f  java: ", secs)
                        + "touch editor marker failed (\"" + line + "\") in " + dir + ": " + cause + "\n")
                        .getBytes(StandardCharsets.UTF_8));
            }
            if (before > 0) box.setLastModified(before);
        } catch (Exception e) {
            Log.w(TAG, "touch controls: cannot write the editor marker failure either", e);
        }
    }
    // The combo lines TouchPad queued (made / changed / deleted), written out as they stand.
    private void drainEditorMarks() {
        for (String line : pad.drainEditorEvents()) editorMark(line);
    }

    // The file replaced whole (a .part then a rename); no file when every control is at its default place.
    private void writeLayout() {
        File f = layoutFile(getContext());
        if (!pad.moved()) {
            if (f.isFile() && !f.delete()) Log.w(TAG, "touch controls: cannot delete " + f);
            Log.i(TAG, "touch controls: default places");
            editorMark("layout saved (default places, no file) combos=" + pad.comboCount());
            return;
        }
        File part = new File(f.getPath() + ".part");
        try (FileOutputStream out = new FileOutputStream(part)) {
            out.write(pad.layoutText().getBytes(StandardCharsets.UTF_8));
        } catch (Exception e) {
            Log.w(TAG, "touch controls: cannot write " + part, e);
            editorMark("layout save failed (cannot write) combos=" + pad.comboCount());
            return;
        }
        if (!part.renameTo(f)) {
            Log.w(TAG, "touch controls: cannot rename " + part);
            editorMark("layout save failed (cannot rename) combos=" + pad.comboCount());
        } else {
            Log.i(TAG, "touch controls: layout saved\n" + pad.layoutText());
            editorMark("layout saved combos=" + pad.comboCount());
        }
    }

    /** True while the controls are on the screen (the game's Back menu offers moving them only then). */
    public boolean controlsShown() { return shown && !portrait; }

    /** S114 PADVIS: the corner icon's view (GameActivity adds it over this one); null in the standalone editor. */
    public View toggle() { return toggle; }

    /** v0.6.0: the settings gear's view (GameActivity adds it over this one); null in the standalone editor. */
    public View gear() { return gear; }

    // The icon was tapped: the game library flips the pad for the menus / the pause, then the pass shows or holds it.
    private void onToggleTap() {
        PadToggle.poll(true);
        if (vibrate) buzz();
        updateShown();
    }
    public boolean editing() { return pad.editing(); }

    /** The edit mode: drags move the controls; nothing reaches the game until it ends. */
    public void startEdit(EditListener listener) {
        if (pad.editing()) return;
        editListener = listener;
        syncLanguage(true);  // S159: the language as it is now, not as it was when this view was made
        pad.startEdit();
        sendPad();
        Log.i(TAG, "touch controls: edit mode");
        editorMark("editor opened (" + (standalone ? "launcher" : "in-game") + ") combos=" + pad.comboCount());
        invalidate();
        updateShown();  // the gear steps aside for the editor
    }
    /** Back while editing: the editor asks first when there are unsaved changes (S159); with nothing to lose it
     * ends without keeping them. */
    public void cancelEdit() {
        if (pad.requestCancel()) invalidate();
        else endEdit(false);
    }

    private void endEdit(boolean save) {
        if (!pad.editing()) return;
        drainEditorMarks();  // a combo made or deleted in this edit, before the closing line judges it
        pad.endEdit(save);
        if (save) writeLayout();
        Log.i(TAG, "touch controls: edit mode " + (save ? "done" : "cancelled"));
        editorMark("editor closed (" + (save ? "saved" : "cancelled, changes thrown away")
                + ") combos=" + pad.comboCount());
        invalidate();
        updateShown();
        EditListener l = editListener;
        editListener = null;
        if (l != null) l.onEditEnded(save);
    }

    private void sendPad() {
        if (standalone) return;
        try {
            nativeUpdate(pad.buttons(), pad.lx(), pad.ly(), pad.rx(), pad.ry(), pad.lt(), pad.rt());
        } catch (UnsatisfiedLinkError ignored) {
        }
    }

    /**
     * Session 95 (LADDER): hide the touch controls only when the game's input driver really opened a pad. Android lists devices the
     * game cannot use (an unmapped pad, a keyboard with gamepad buttons); the old check hid the touch controls for them and left no
     * controls at all. Before the game's input is up (-1), or without the native library (the standalone editor), Android's list decides
     * only for the editor; in the game the controls stay shown until the driver says a pad opened.
     */
    private boolean padOpened() {
        try {
            return nativeRealPads() > 0;
        } catch (UnsatisfiedLinkError e) {
            return controllerConnected();
        }
    }

    /** A real controller (not the phone's own buttons, not a virtual device). */
    static boolean controllerConnected() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d == null || d.isVirtual()) continue;
            int s = d.getSources();
            if ((s & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                    || (s & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK) return true;
        }
        return false;
    }

    private final Runnable recheck = this::updateShown;  // Session 95 (LADDER): 1 Hz in automatic mode

    // S141 (button style): the in-game panel's choice, polled here with the rest of updateShown (every 200 ms, like
    // nativePanelOpen): a change while playing redraws the pad at once, no restart. The standalone editor has no game
    // library, so it keeps the style its intent carried.
    private void syncButtonStyle() {
        if (standalone) return;
        int style = buttonStyle();
        if (style != pad.buttonStyle()) {
            pad.setButtonStyle(style);
            invalidate();
        }
    }

    // S159: the editor's language, kept in step like the button style. The launcher and the in-game panel both
    // save the choice to launcher_settings.json the moment it is picked (16 = Indonesian; automatic and every
    // other language read as English here, the same rule the launcher's own words follow), so watching that
    // file's stamp is enough. Forced when the editor opens; on the 200 ms pass only while it is open.
    private void syncLanguage(boolean force) {
        long stamp = settingsFile.lastModified() * 31 + settingsFile.length();
        if (!force && stamp == settingsStamp) return;
        settingsStamp = stamp;
        boolean indonesian = UserFolder.isIndonesian(getContext());
        if (indonesian != pad.indonesian()) {
            pad.setIndonesian(indonesian);
            invalidate();
        }
    }

    private void updateShown() {
        syncButtonStyle();  // S141: the panel's button style, live (no restart)
        if (pad.editing()) syncLanguage(false);  // S159: and the editor's language with it
        // (Kept on the screen while editing, even if a controller connects meanwhile.)
        boolean want = standalone || pad.editing() || mode == MODE_ALWAYS || (mode == MODE_AUTO && !(controllerConnected() && padOpened()));
        // S114 PADVIS: the menu touch (src/touch_padvis.h) hides the controls on the menus until the corner icon brings them back, keeps them
        // in a match and in the pause (the icon hides them there). Hidden that way the virtual pad stays attached and neutral, as for the
        // music picker below (a touch-only phone's only pad).
        final boolean base = want;
        final int vis = standalone || pad.editing() ? PadToggle.PAD : PadToggle.poll(false);
        boolean menuHide = false;
        if (want && (vis & PadToggle.PAD) == 0) {
            want = false;
            menuHide = true;
        }
        // Lane 292: the music picker takes the touches. Lane 297b: the virtual pad stays attached meanwhile (on a touch-only phone it is the
        // only pad: detaching it reads as "controller disconnected"); the picker's PadGate zeroes what the guest sees, we send neutral.
        final boolean possible = !standalone && pickerPossible();
        final boolean pickerUp = possible && !pad.editing() && pickerOpen();
        boolean pickerHide = false;
        if (want && pickerUp) {
            want = false;
            pickerHide = true;
        }
        // v0.6.0: the settings panel takes the touches, the same contract as the music picker above (the panel's
        // own PadGate zeroes what the guest sees). The gear stays visible while the panel is open: it is the close
        // control. Not while editing the layout: the edit mode keeps the controls.
        final boolean panelUp = !standalone && !pad.editing() && panelOpen();
        boolean panelHide = false;
        if (want && panelUp) {
            want = false;
            panelHide = true;
        }
        if (!standalone && mode != MODE_OFF) {
            // Automatic mode: the native pad count changes without any Android event. Lane 297b: the picker opens / closes without one.
            // S114 PADVIS: the game's menus / match / pause change without one too: look again every 200 ms.
            handler.removeCallbacks(recheck);
            handler.postDelayed(recheck, 200);
        }
        if (want != shown) {
            shown = want;
            setVisibility(shown ? VISIBLE : GONE);
            Log.i(TAG, "touch controls " + (shown ? "shown" : "hidden") + " (mode " + mode + ")");
            if (!shown) pad.cancel();
            updateExclusion();  // Session 100: Back from the edges whenever the controls are not on the screen
        }
        final boolean holdNow = pickerHide || menuHide || panelHide;
        if (holdNow != hold) {
            hold = holdNow;
            if (hold) pad.cancel();
        }
        syncActive();
        if (hold) sendPad();  // a neutral state
        // S114 PADVIS: the corner icon (only where the controls could show at all: not with a real controller, not over the music picker, not
        // while editing), clear of the controls while they are drawn; and the game library told whether they are on the screen.
        // S146: a hidden control's place is free for the icon and the gear (shownBoxes).
        if (toggle != null)
            toggle.update(base && !pad.editing() && !pickerUp && !panelUp && (vis & PadToggle.ICON) != 0, shown && !portrait ? pad.shownBoxes() : null);
        // v0.6.0: the settings gear (always there in a game, open or not: it is the close control too). Its place
        // follows the controls' boxes, the corner icon's rule. S159: not while editing - it sits over the editor
        // and could take a tap meant for the card, and the panel it opens is no use mid-edit.
        if (gear != null) {
            gear.setVisibility(pad.editing() ? GONE : VISIBLE);
            if (!pad.editing()) gear.update(shown && !portrait ? pad.shownBoxes() : null, panelUp);
        }
        if (!standalone) PadToggle.padOnScreen(shown && !portrait);
    }

    // Attach / remove the game's virtual pad to match; retried every second until the game's input is up.
    private final Runnable retry = this::syncActive;
    private void syncActive() {
        handler.removeCallbacks(retry);
        final boolean target = shown || hold;
        if (standalone || target == active) return;
        try {
            if (nativeSetActive(target) || !target) active = target;
        } catch (UnsatisfiedLinkError e) {
            Log.w(TAG, "touch controls: the game library is not loaded yet");
        }
        if (target != active) handler.postDelayed(retry, 1000);
    }

    @Override public void onInputDeviceAdded(int id) { updateShown(); }
    @Override public void onInputDeviceRemoved(int id) { updateShown(); }
    @Override public void onInputDeviceChanged(int id) { updateShown(); }

    // The layout is for a landscape screen only; while the view is taller than wide (a moment during rotation) it draws
    // nothing and lets touches through.
    private boolean portrait;

    // Session 95 (LADDER, plan item 13): the edge swipe that means Back (gesture navigation) must not fire from a thumb on the left or
    // right controls. Session 100 (Jarrod, 2026-11-11: "something we lost in the 0.3.0 version: the ability to escape back to the
    // launcher with a back input, aka swiping the left side of the screen"): the full-height strips took Back away from the whole edge,
    // controls shown or not. Now only while the controls are on the screen, and only the lower part of each edge where the stick and the
    // buttons sit: the upper part of either edge is Back again.
    @Override
    protected void onLayout(boolean changed, int l, int t, int r, int b) {
        super.onLayout(changed, l, t, r, b);
        if (changed) updateExclusion();
    }

    private void updateExclusion() {
        if (android.os.Build.VERSION.SDK_INT < 29) return;
        java.util.ArrayList<android.graphics.Rect> rects = new java.util.ArrayList<>();
        int w = getWidth(), h = getHeight();
        if (shown && !portrait && w > 0 && h > 0) {
            int edge = Math.round(48 * getResources().getDisplayMetrics().density);
            int top = h - Math.round(h * 0.4f);
            rects.add(new android.graphics.Rect(0, top, edge, h));
            rects.add(new android.graphics.Rect(w - edge, top, w, h));
        }
        setSystemGestureExclusionRects(rects);
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        portrait = h > w;
        if (portrait) pad.cancel();
        else pad.layout(w, h, size, opacity);
        updateExclusion();
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (portrait) return;
        painter.canvas = canvas;
        pad.draw(painter);
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (!shown || portrait) return false;
        // The performance overlay's bar (src/perf_overlay.h): a touch that starts on it while it is draggable
        // is not the pad's — let it fall through to the game surface, where the bar drags it. The first
        // finger only: a second finger's DOWN cannot un-consume a gesture the pad already owns.
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN && hudHit(e.getX(), e.getY(), getWidth(), getHeight())) return false;
        if (pad.editing()) return onEditTouch(e);
        int before = pad.buttons();
        float beforeLt = pad.lt(), beforeRt = pad.rt();
        boolean changed = false;
        int action = e.getActionMasked();
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                int i = e.getActionIndex();
                changed = pad.down(e.getPointerId(i), e.getX(i), e.getY(i));
                break;
            }
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < e.getPointerCount(); i++) changed |= pad.move(e.getPointerId(i), e.getX(i), e.getY(i));
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                changed = pad.up(e.getPointerId(e.getActionIndex()));
                break;
            case MotionEvent.ACTION_CANCEL:
                changed = pad.cancel();
                break;
            default:
                break;
        }
        if (changed) {
            if (!active) syncActive();
            sendPad();
            // S159: a trigger (or a combo of triggers) buzzes too, not only a button bit.
            if (vibrate && ((pad.buttons() & ~before) != 0
                    || (pad.lt() > 0 && beforeLt == 0) || (pad.rt() > 0 && beforeRt == 0))) buzz();
            invalidate();
        }
        return true;
    }

    private boolean onEditTouch(MotionEvent e) {
        boolean redraw = false;
        int done = TouchPad.EDIT_NONE;
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                int i = e.getActionIndex();
                redraw = pad.editDown(e.getPointerId(i), e.getX(i), e.getY(i));
                break;
            }
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < e.getPointerCount(); i++) redraw |= pad.editMove(e.getPointerId(i), e.getX(i), e.getY(i));
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP: {
                int i = e.getActionIndex();
                done = pad.editUp(e.getPointerId(i), e.getX(i), e.getY(i));
                redraw = true;
                break;
            }
            case MotionEvent.ACTION_CANCEL:
                for (int i = 0; i < e.getPointerCount(); i++) pad.editUp(e.getPointerId(i), -1, -1);
                redraw = true;
                break;
            default:
                break;
        }
        drainEditorMarks();
        if (done == TouchPad.EDIT_DONE) endEdit(true);
        else if (done == TouchPad.EDIT_CANCEL) endEdit(false);
        else if (redraw) {
            invalidate();
            // S159: the card's fade and the Reset-this notice finish on their own; draw again until they settle.
            handler.removeCallbacks(editTick);
            if (pad.cardAnimating()) handler.postDelayed(editTick, 16);
        }
        return true;
    }

    private final Runnable editTick = this::editTickStep;

    private void editTickStep() {
        invalidate();
        if (pad.editing() && pad.cardAnimating()) handler.postDelayed(editTick, 16);
    }

    private void buzz() {
        Vibrator v = (Vibrator) getContext().getSystemService(Context.VIBRATOR_SERVICE);
        if (v != null && v.hasVibrator()) v.vibrate(VibrationEffect.createOneShot(12, VibrationEffect.DEFAULT_AMPLITUDE));
    }

    /** TouchPad's drawing on an Android Canvas. */
    private static final class CanvasPainter implements TouchPad.Painter {
        Canvas canvas;
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF rect = new RectF();
        CanvasPainter() {
            paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
            paint.setTextAlign(Paint.Align.CENTER);
            paint.setStrokeCap(Paint.Cap.ROUND);
            paint.setStrokeJoin(Paint.Join.ROUND);
        }
        private void set(int argb, boolean fill, float stroke) {
            paint.setColor(argb);
            paint.setStyle(fill ? Paint.Style.FILL : Paint.Style.STROKE);
            paint.setStrokeWidth(stroke);
        }
        @Override public void circle(float cx, float cy, float r, int argb, boolean fill, float stroke) {
            set(argb, fill, stroke);
            canvas.drawCircle(cx, cy, r, paint);
        }
        @Override public void roundRect(float l, float t, float r, float b, float radius, int argb, boolean fill, float stroke) {
            set(argb, fill, stroke);
            rect.set(l, t, r, b);
            canvas.drawRoundRect(rect, radius, radius, paint);
        }
        @Override public void line(float x0, float y0, float x1, float y1, int argb, float stroke) {
            set(argb, false, stroke);
            canvas.drawLine(x0, y0, x1, y1, paint);
        }
        @Override public void text(String s, float cx, float cy, float size, int argb) {
            set(argb, true, 0);
            paint.setTextSize(size);
            Paint.FontMetrics m = paint.getFontMetrics();
            canvas.drawText(s, cx, cy - (m.ascent + m.descent) / 2, paint);
        }
        @Override public float textWidth(String s, float size) {
            paint.setTextSize(size);
            return paint.measureText(s);
        }
    }

    /**
     * v0.6.0: the settings gear, top right, in the Java overlay layer (above the game and above the touch
     * controls, the PadToggle / CaseButton layer). The game has no gear glyph in its own art
     * (work/ui-design-language.md §3.5), so this one is drawn in-style: a bold angular gear, white on a dark
     * disc, red (#CB0100) while the panel is open — not a thin-line Android settings icon, not a circle with a
     * cog outline. Placement copies PadToggle's rule (radius 0.042 of the height unit, margin 0.02, walk to the
     * nearest free spot clear of the controls): the top strip is free in the default layout (RT / RB sit at
     * 20% of the height down, VIEW / START at the top centre), the bottom right is PadToggle's spot, and the
     * top left is CaseButton's. A tap on it never reaches the game or the controls; every other touch goes
     * through. It stays visible while the panel is open: it is the close control.
     */
    public static final class GearButton extends View {
        // Sizes in units of the screen's height (TouchPad's unit on a phone), PadToggle's values.
        static final float R = 0.042f, MARGIN = 0.02f, CLEAR = 0.012f, STEP = 0.01f;

        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF rect = new RectF();
        private java.util.List<Object[]> boxes;  // the controls' boxes while they are drawn, else null
        private float cx = -1, cy = -1, r;
        private boolean down, open;

        public GearButton(Context context) {
            super(context);
            setFocusable(false);
            setVisibility(VISIBLE);  // always there in a game (GameActivity only adds it to a game run)
            paint.setStrokeCap(Paint.Cap.ROUND);
            paint.setStrokeJoin(Paint.Join.ROUND);
        }

        /** The overlay's pass: the drawn controls' boxes (null when they are not on the screen) and whether the panel is open. */
        public void update(java.util.List<Object[]> controls, boolean panelOpen) {
            boxes = controls;
            boolean changed = panelOpen != open;
            open = panelOpen;
            if (place() || changed) invalidate();
        }

        // The top-right spot, or the nearest one left along the top edge / down the right edge clear of every control. True when it moved.
        private boolean place() {
            int w = getWidth(), h = getHeight();
            if (w <= 0 || h <= 0 || h > w) return false;
            float unit = Math.min(h, w / TouchPad.kMinAspect);
            r = R * unit;
            float x0 = w - (MARGIN * unit + r), y0 = MARGIN * unit + r, step = STEP * unit, nx = x0, ny = y0;
            for (int k = 0; k * step < w / 2f; k++) {
                if (free(x0 - k * step, y0, unit)) { nx = x0 - k * step; break; }
                if (y0 + k * step < h / 2f && free(x0, y0 + k * step, unit)) { ny = y0 + k * step; break; }
            }
            boolean moved = nx != cx || ny != cy;
            cx = nx;
            cy = ny;
            return moved;
        }

        private boolean free(float x, float y, float unit) {
            if (boxes == null) return true;
            float e = r + CLEAR * unit;
            for (Object[] b : boxes) {
                float[] p = (float[]) b[1];
                if (x - e < p[2] && p[0] < x + e && y - e < p[3] && p[1] < y + e) return false;
            }
            return true;
        }

        @Override
        protected void onSizeChanged(int w, int h, int oldw, int oldh) {
            place();
        }

        private boolean inside(float x, float y) {
            float dx = x - cx, dy = y - cy, reach = r * 1.25f;
            return cx >= 0 && dx * dx + dy * dy <= reach * reach;
        }

        // A finger that goes down on the gear is the gear's until it lifts (a tap when it lifts on it); any other touch goes through.
        @Override
        public boolean onTouchEvent(MotionEvent e) {
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    down = inside(e.getX(), e.getY());
                    if (down) invalidate();
                    return down;
                case MotionEvent.ACTION_UP:
                    if (down) {
                        down = false;
                        if (inside(e.getX(), e.getY())) {
                            panelToggle();
                            open = panelOpen();
                            invalidate();
                        }
                        return true;
                    }
                    return false;
                case MotionEvent.ACTION_CANCEL:
                    if (down) invalidate();
                    down = false;
                    return true;
                default:
                    return down;
            }
        }

        @Override
        protected void onDraw(Canvas canvas) {
            if (cx < 0 || getHeight() > getWidth()) return;  // portrait: nothing (the game is landscape-only)
            // The disc: dark, low opacity, a light rim (brighter while pressed), PadToggle's colours.
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(down ? 0x70000000 : 0x48000000);
            canvas.drawCircle(cx, cy, r, paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(r * 0.07f);
            paint.setColor(down ? 0xC0FFFFFF : 0x80FFFFFF);
            canvas.drawCircle(cx, cy, r, paint);
            // The gear: eight square teeth around a ring, bold and angular; white, red (#CB0100) while the
            // panel is open. The centre is the disc showing through, so it reads as a hole.
            int ink = open ? 0xFFCB0100 : (down ? 0xE0FFFFFF : 0xA0FFFFFF);
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(ink);
            float toothW = r * 0.30f, toothOut = r * 0.92f, toothIn = r * 0.58f, ring = r * 0.62f, hole = r * 0.28f;
            canvas.save();
            canvas.translate(cx, cy);
            for (int k = 0; k < 8; k++) {
                canvas.save();
                canvas.rotate(k * 45f);
                rect.set(-toothW / 2, -toothOut, toothW / 2, -toothIn);
                canvas.drawRect(rect, paint);
                canvas.restore();
            }
            canvas.restore();
            canvas.drawCircle(cx, cy, ring, paint);
            paint.setColor(down ? 0x70000000 : 0x48000000);
            canvas.drawCircle(cx, cy, hole, paint);
        }
    }
}
