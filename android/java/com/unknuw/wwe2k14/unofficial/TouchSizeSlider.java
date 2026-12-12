// wwe2k14 Android port (S114 lane PADSIZE, Jarrod 2026-12-02: "a little slider that appears above the input (or below if
// too close to the top bounds of the screen) that you can slide to adjust size"): a control's own size and the slider
// maths behind it. Plain Java with no Android types (TouchPad's rule), so tools/android/touch_preview checks it on the
// PC (TouchSizeTest.java).
//
// A control's own size k multiplies the launcher's overall Size: drawn radius = default * Size * k, and the touch area is
// the drawn shape (TouchPad.Control.hit reads the same radius). k runs from kMin to kMax; the slider is logarithmic so
// 100% sits in the middle and halving / doubling are the same distance; near 100% it snaps to exactly 1 so a player can
// put a control back to its plain size by feel.
//
// S146 (the button editor): the floating slider above the control is gone - the selected control's panel carries the
// size slider now (TouchPad.drawPanel), and two fingers pinch a control to the same k. What is left here is the range
// and the position <-> size mapping both of them share.
package com.unknuw.wwe2k14.unofficial;

public final class TouchSizeSlider {
    private TouchSizeSlider() {}

    public static final float kMin = 0.5f, kMax = 2f;
    /** Within this of 1 (as a factor) the slider snaps to exactly 1. */
    static final float kSnap = 0.04f;

    /** A saved or computed size kept in range (not finite = 1). */
    public static float clamp(float k) {
        if (!Float.isFinite(k)) return 1f;
        return Math.max(kMin, Math.min(kMax, k));
    }

    /** Slider position t (0..1) -> size: 2^(2t - 1) (0.5 at the left, 1 in the middle, 2 at the right), snapped near 1. */
    public static float kFromT(float t) {
        t = Math.max(0f, Math.min(1f, t));
        float k = (float) Math.pow(2.0, 2.0 * t - 1.0);
        if (Math.abs(k - 1f) < kSnap) k = 1f;
        return clamp(k);
    }

    /** Size -> slider position t (0..1); the inverse of kFromT away from the snap. */
    public static float tFromK(float k) {
        k = clamp(k);
        float t = (float) ((Math.log(k) / Math.log(2.0) + 1.0) / 2.0);
        return Math.max(0f, Math.min(1f, t));
    }
}
