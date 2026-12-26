package com.dishii.soh;

import android.app.Presentation;
import android.widget.FrameLayout;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.drawable.Drawable;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Display;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;
import java.util.Arrays;

/** One SDL game, with a non-focus-stealing touch dashboard on the second display. */
final class DualScreen implements DisplayManager.DisplayListener {
    private final MainActivity activity;
    private final DisplayManager displays;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private DashboardWindow window;
    private int[] state = new int[51];
    private String[] labels = { "C-left", "C-down", "C-right", "D-up", "D-down", "D-left", "D-right" };
    private boolean resumed, navigating, selectingTarget;
    private int armed = -1;
    private int cell, target, sequence = -1;
    private int lastReaderSession = -1;
    private int dashboardSession = -1;
    private int navigationRequest = -1;
    private boolean controllerNavigation;
    private int pageIndex, gearCell;
    private static final String[] TAB_NAMES = {"Map", "Items", "Equipment", "Guide"};
    private boolean stickNeutral = true;
    private static final int FRAME_WIDTH = 1280, FRAME_HEIGHT = 960;
    private int[] frame;
    private Bitmap bitmap;
    private final Runnable poll = new Runnable() {
        @Override public void run() {
            if (!resumed) return;
            int previousFirstPage = firstPage();
            int[] previousState = state;
            state = activity.dualScreenState();
            if (state[6] < 0 || state[7] == 0) sequence = -1;
            Display display = findDisplay();
            boolean windowChanged = false;
            if (state[0] == 0 || display == null) closeWindow();
            else if (window == null || window.getDisplay().getDisplayId() != display.getDisplayId()) {
                closeWindow();
                try {
                    ensureFrameBuffers();
                    window = new DashboardWindow(activity, display);
                    window.show();
                    windowChanged = true;
                } catch (WindowManager.InvalidDisplayException | WindowManager.BadTokenException e) {
                    closeWindow();
                }
            }
            if (dashboardSession != state[37] || pageIndex < firstPage() ||
                    (!navigating && previousFirstPage != firstPage())) {
                dashboardSession = state[37];
                selectPage(0, false);
            }
            if (pageIndex == 3 && (state[32] == 0 || state[6] < 0)) selectPage(0, false);
            if (navigating && state[1] == 0) setNavigating(false);
            if (navigationRequest < 0) navigationRequest = state[8];
            else if (navigationRequest != state[8]) {
                navigationRequest = state[8];
                setNavigation(true, true);
            }
            activity.setDualScreenOverlayHidden(window != null && state[6] >= 0 && sequence > 0);
            if (window != null) {
                String[] previousLabels = labels;
                labels = activity.dualScreenLabels();
                boolean dirty = windowChanged || !Arrays.equals(previousState, state) ||
                        !Arrays.equals(previousLabels, labels);
                if (state[6] >= 0 && state[7] > 0 && sequence != state[7] && frame != null && bitmap != null &&
                        activity.dualScreenPixels(frame)) {
                    bitmap.setPixels(frame, 0, FRAME_WIDTH, 0, 0, FRAME_WIDTH, FRAME_HEIGHT);
                    sequence = state[7];
                    dirty = true;
                }
                window.updateGuide();
                if (dirty) window.dashboard.invalidate();
            }
            handler.postDelayed(this, window != null ? 50 : 250);
        }
    };

    DualScreen(MainActivity activity) {
        this.activity = activity;
        displays = (DisplayManager) activity.getSystemService(Context.DISPLAY_SERVICE);
    }
    void resume() {
        if (resumed) return;
        resumed = true;
        displays.registerDisplayListener(this, handler);
        handler.post(poll);
    }
    void pause() {
        resumed = false;
        handler.removeCallbacks(poll);
        displays.unregisterDisplayListener(this);
        closeWindow();
    }
    private Display findDisplay() {
        for (Display display : displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)) {
            if (display.isValid() && display.getState() == Display.STATE_ON &&
                    display.getDisplayId() != activity.getWindowManager().getDefaultDisplay().getDisplayId()) return display;
        }
        return null;
    }
    private void ensureFrameBuffers() {
        if (frame == null) frame = new int[FRAME_WIDTH * FRAME_HEIGHT];
        if (bitmap == null || bitmap.isRecycled()) {
            bitmap = Bitmap.createBitmap(FRAME_WIDTH, FRAME_HEIGHT, Bitmap.Config.ARGB_8888);
        }
    }
    private void releaseFrameBuffers() {
        frame = null;
        if (bitmap != null) {
            bitmap.recycle();
            bitmap = null;
        }
    }
    private void closeWindow() {
        if (window == null && !navigating) {
            releaseFrameBuffers();
            return;
        }
        activity.dualScreenSurface(false);
        activity.setDualScreenOverlayHidden(false);
        setNavigating(false);
        if (window != null) { DashboardWindow old = window; window = null; old.dismiss(); }
        releaseFrameBuffers();
        sequence = -1;
    }
    private int firstPage() {
        return 0;
    }
    private int pageCount() {
        return (state[32] != 0 ? 4 : 3) - firstPage();
    }
    private void setNavigating(boolean value) {
        setNavigation(value, false);
    }
    private void setNavigation(boolean value, boolean controller) {
        selectPage(value ? 1 : 0, controller);
    }
    private void selectPage(int page, boolean controller) {
        boolean value = page != 0 || controller;
        page = Math.max(page, firstPage());
        if (page == 3 && state[32] == 0) return;
        if (page != pageIndex) {
            selectingTarget = false;
            armed = -1;
        }
        pageIndex = page;
        activity.dualScreenPage(page);
        if (navigating == value && controllerNavigation == controller && (!value || state[2] != 0)) return;
        controllerNavigation = controller;
        navigating = value;
        if (!value) { selectingTarget = false; armed = -1; }
        activity.dualScreenFocus(value, controller);
        if (window != null) window.dashboard.invalidate();
    }
    private void confirm() {
        if (!navigating || state[1] == 0) return;
        if (pageIndex == 0) { activity.dualScreenFloor(-1); return; }
        if (pageIndex == 2) { activity.dualScreenGear(gearCell, state[6]); return; }
        if (pageIndex == 3) {
            if (window.guide != null) window.guide.press();
            return;
        }
        if (!selectingTarget) {
            if ((state[3] & (1 << cell)) == 0) return;
            if (armed >= 0) {
                activity.dualScreenAssign(cell, armed + 1, state[6]);
                armed = -1;
                return;
            }
            selectingTarget = true;
            target = 0;
        } else if ((state[4] & (1 << target)) != 0) {
            activity.dualScreenAssign(cell, target + 1, state[6]);
            selectingTarget = false;
        }
    }
    private void move(int dx, int dy) {
        if (pageIndex == 0) {
            if (dy != 0) {
                int slot = state[40] >= 0 ? state[40] : state[39];
                for (int i = slot + dy; i >= 0 && i < 8; i += dy) {
                    if (state[41+i] != 0) { activity.dualScreenFloor(i); break; }
                }
            }
            return;
        }
        if (pageIndex == 3 && window.guide != null) {
            window.guide.move(dx, dy);
            return;
        }
        if (pageIndex == 2) {
            gearCell = 3 * Math.floorMod(gearCell / 3 + dy, 4) + Math.floorMod(gearCell % 3 + dx, 3);
            return;
        }
        if (selectingTarget) {
            int step = dx + dy;
            for (int i = 0; i < 7; i++) {
                target = Math.floorMod(target + step, 7);
                if ((state[4] & (1 << target)) != 0) break;
            }
        }
        else cell = Math.floorMod(cell / 6 + dy, 4) * 6 + Math.floorMod(cell % 6 + dx, 6);
        if (window != null) window.dashboard.invalidate();
    }
    boolean key(KeyEvent event) {
        if (window == null) return false;
        final int code = event.getKeyCode();
        if (code == KeyEvent.KEYCODE_VOLUME_UP || code == KeyEvent.KEYCODE_VOLUME_DOWN ||
                code == KeyEvent.KEYCODE_VOLUME_MUTE) return false;
        if (code == KeyEvent.KEYCODE_BUTTON_THUMBL && (state[0] & 2) != 0) {
            if (event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0 && state[1] != 0)
                setNavigation(!controllerNavigation, !controllerNavigation);
            return true;
        }
        if (!controllerNavigation) return false;
        if (event.getAction() == KeyEvent.ACTION_DOWN) {
            switch (code) {
                case KeyEvent.KEYCODE_BUTTON_L1:
                case KeyEvent.KEYCODE_BUTTON_R1:
                    if (event.getRepeatCount() == 0) {
                        int next = firstPage() + Math.floorMod(pageIndex - firstPage() +
                                (code == KeyEvent.KEYCODE_BUTTON_R1 ? 1 : -1), pageCount());
                        selectPage(next, true);
                    }
                    break;
                case KeyEvent.KEYCODE_DPAD_LEFT: move(-1, 0); break;
                case KeyEvent.KEYCODE_DPAD_RIGHT: move(1, 0); break;
                case KeyEvent.KEYCODE_DPAD_UP: move(0, -1); break;
                case KeyEvent.KEYCODE_DPAD_DOWN: move(0, 1); break;
                case KeyEvent.KEYCODE_BUTTON_A: if (event.getRepeatCount() == 0) confirm(); break;
                case KeyEvent.KEYCODE_BUTTON_B:
                case KeyEvent.KEYCODE_BACK:
                    if (selectingTarget) selectingTarget = false;
                    else if (armed >= 0) armed = -1;
                    else setNavigating(false);
                    break;
                case KeyEvent.KEYCODE_BUTTON_START: setNavigating(false); break;
            }
        }
        return true;
    }
    boolean motion(MotionEvent event) {
        if (!controllerNavigation || (event.getSource() & InputDevice.SOURCE_JOYSTICK) == 0) return false;
        if (pageIndex == 2) {
            float turn = event.getAxisValue(MotionEvent.AXIS_Z);
            if (Math.abs(turn) > .18f) activity.dualScreenRotate(Math.round(turn * 1100));
        }
        float x = event.getAxisValue(MotionEvent.AXIS_X), y = event.getAxisValue(MotionEvent.AXIS_Y);
        float hatX = event.getAxisValue(MotionEvent.AXIS_HAT_X), hatY = event.getAxisValue(MotionEvent.AXIS_HAT_Y);
        if (Math.abs(hatX) > .5f || Math.abs(hatY) > .5f) { x = hatX; y = hatY; }
        if (Math.abs(x) < .35f && Math.abs(y) < .35f) stickNeutral = true;
        else if (stickNeutral) {
            stickNeutral = false;
            if (Math.abs(x) >= Math.abs(y)) move(x > 0 ? 1 : -1, 0);
            else move(0, y > 0 ? 1 : -1);
        }
        return true;
    }
    @Override public void onDisplayAdded(int id) { handler.removeCallbacks(poll); handler.post(poll); }
    @Override public void onDisplayChanged(int id) { onDisplayAdded(id); }
    @Override public void onDisplayRemoved(int id) { onDisplayAdded(id); }

    private final class DashboardWindow extends Presentation {
        Dashboard dashboard;
        FrameLayout root;
        DualScreenGuide guide;
        int guideQuest, guideFile, guideSession;
        void updateGuide() {
            if (guide != null && (pageIndex != 3 || guideQuest != state[33] || guideFile != state[34] || guideSession != state[37])) {
                root.removeView(guide); guide.close(); guide = null;
            }
            if (pageIndex == 3 && sequence > 0 && guide == null) {
                guideQuest = state[33]; guideFile = state[34];
                guideSession = state[37];
                guide = new DualScreenGuide(activity, getContext(), guideQuest, guideFile, state[6],
                        guideSession != lastReaderSession);
                lastReaderSession = guideSession;
                FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(-1, Math.round(dashboard.top + dashboard.page.bottom * dashboard.scale));
                root.addView(guide, lp);
            }
            if (guide != null) guide.updateScene(state[6]);
        }
        DashboardWindow(Context context, Display display) { super(context, display); }
        @Override protected void onCreate(Bundle bundle) {
            super.onCreate(bundle);
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE |
                    WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            dashboard = new Dashboard(getContext());
            root = new FrameLayout(getContext());
            root.addView(dashboard);
            setContentView(root);
            getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN |
                    View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
            setOnDismissListener(dialog -> {
                if (guide != null) { guide.close(); guide = null; }
                activity.dualScreenSurface(false);
                setNavigating(false);
                if (window == this) window = null;
            });
        }
    }
    private final class Dashboard extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
        private float scale, left, top;
        private final Drawable loadingIcon;
        private final Path triforce = new Path();

        private void addTriforceTriangle(float x, float y) {
            triforce.moveTo(x, y);
            triforce.lineTo(x - 16, y + 27.7f);
            triforce.lineTo(x + 16, y + 27.7f);
            triforce.close();
        }
        Dashboard(Context context) {
            super(context);
            setBackgroundColor(Color.rgb(10, 13, 18));
            addTriforceTriangle(160, 116.3f);
            addTriforceTriangle(144, 144);
            addTriforceTriangle(176, 144);
            loadingIcon = context.getDrawable(context.getApplicationInfo().icon);
            loadingIcon.setBounds(112, 96, 208, 192);
        }
        @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) {
            scale = Math.min(w / 320f, h / 288f);
            left = (w - 320 * scale) / 2;
            top = (h - 288 * scale) / 2;
            activity.dualScreenSurface(w > 0 && h > 0);
        }
        private void text(Canvas canvas, String text, float x, float y, int color, float size) {
            paint.setColor(color); paint.setTextSize(size); paint.setStyle(Paint.Style.FILL);
            canvas.drawText(text, x, y, paint);
        }
        // Coordinates in the native HUD capture, and their destinations on the touch screen.
        private final RectF pageSource = new RectF(64, 80, 256, 210);
        // The pause artwork is three 80x32 tiles across and five tiles tall.
        private static final float PAGE_BOTTOM = 262;
        private final RectF page = new RectF(32, PAGE_BOTTOM - 256 * (160f / 240), 288, PAGE_BOTTOM);
        private static final float TAB_TOP = 267;
        private final Rect sourcePixels = new Rect();
        private boolean vanillaHud() { return state[50] == 0; }
        private float hudScale() { return vanillaHud() ? .95f : 1.5f; }
        private final float meterScale = 1f;
        private float meterY(float y) { return 1 + (y - 17) * meterScale; }
        private float hudX(float x) { return x < 160 ? x * hudScale() : 320 - (320 - x) * hudScale(); }
        private float hudY(float y) { return (y - (vanillaHud() ? 0 : 17)) * hudScale(); }
        private float pageX(float x) { return page.left + (x - pageSource.left) * page.width() / pageSource.width(); }
        private float pageY(float y) { return page.top + (y - pageSource.top) * page.height() / pageSource.height(); }
        private void drawCapture(Canvas c, int x, int y, int right, int bottom, RectF dest) {
            sourcePixels.set(x * 4, y * 4, right * 4, bottom * 4);
            paint.setColor(Color.WHITE);
            c.drawBitmap(bitmap, sourcePixels, dest, paint);
        }
        private void drawHudHalf(Canvas c, int left, int right) {
            c.save();
            boolean first = left == 0;
            // Scaling around opposite edges makes the two source halves overlap.
            // Reserve enough of the destination for both rows of ten hearts.
            if (first) {
                c.translate(12, meterY(0));
                c.scale(meterScale, meterScale);
            } else {
                c.translate(320 - 320 * hudScale(), hudY(0));
                c.scale(hudScale(), hudScale());
            }
            c.clipRect(first ? 0 : vanillaHud() ? 150 : 218, 0, right, 115);
            c.clipRect(63, 79, 257, 211, android.graphics.Region.Op.DIFFERENCE);
            c.drawBitmap(bitmap, null, new RectF(0, 0, 320, 240), paint);
            c.restore();
        }
        // The themed HUD stages its D-pad below the hearts in the native capture.
        // Fit all four directions, including ammo, in the space above the pause page.
        private final RectF dpadSource = new RectF(), dpadDest = new RectF();
        private boolean layoutDpad() {
            int up = 9 + 3 * 3, down = up + 3;
            if (state[up + 1] < 120) return false;
            dpadSource.set(0, state[up + 1] - 1, 63, state[down + 1] + state[down + 2] + 3);
            // WWHD reserves both heart rows and the magic meter even on a new file.
            float metersBottom = meterY(30 + (state[50] == 2 ? 18 : state[30]));
            float available = page.top - metersBottom;
            float factor = Math.min(1.8f, (available - 4) / dpadSource.height());
            float y = metersBottom + (available - dpadSource.height() * factor) / 2;
            float nativeCenter = state[up] + state[up + 2] / 2f;
            // The Restoration cluster is centered at 57 in the dashboard coordinate system.
            float center = nativeCenter * 1.5f;
            float x = center - (nativeCenter - dpadSource.left) * factor;
            dpadDest.set(x, y, x + dpadSource.width() * factor, y + dpadSource.height() * factor);
            return true;
        }
        private RectF slotBounds(int index) {
            int offset = 9 + index * 3;
            float x = state[offset], y = state[offset + 1], size = state[offset + 2];
            if (index >= 3 && layoutDpad()) {
                float factor = dpadDest.width() / dpadSource.width();
                float left = dpadDest.left + (x - dpadSource.left) * factor;
                float top = dpadDest.top + (y - dpadSource.top) * factor;
                return new RectF(left, top, left + size * factor, top + size * factor);
            }
            return new RectF(hudX(x), hudY(y), hudX(x) + size * hudScale(), hudY(y + size));
        }
        private int hitSlot(float x, float y) {
            int nearest = -1;
            float best = Float.MAX_VALUE;
            for (int i = 0; i < 7; i++) {
                if ((state[4] & (1 << i)) == 0) continue;
                RectF r = slotBounds(i);
                float dx = x - r.centerX(), dy = y - r.centerY();
                r.inset(-2, -2);
                if (r.contains(x, y) && dx * dx + dy * dy < best) {
                    nearest = i;
                    best = dx * dx + dy * dy;
                }
            }
            return nearest;
        }
        @Override protected void onDraw(Canvas canvas) {
            canvas.save(); canvas.translate(left, top); canvas.scale(scale, scale);
            paint.setColor(Color.WHITE);
            if (state[38] != 0 && state[6] >= 0) {
                paint.setColor(0xff5a4d31);
                canvas.drawPath(triforce, paint);
            } else if (sequence > 0 && state[6] >= 0 && bitmap != null && !bitmap.isRecycled()) {
                float walletTop = page.top - 16;
                canvas.drawColor(bitmap.getPixel(0, 0));
                drawHudHalf(canvas, 0, 160);
                drawHudHalf(canvas, 160, 320);
                if (layoutDpad()) {
                    drawCapture(canvas, (int) dpadSource.left, (int) dpadSource.top,
                            (int) dpadSource.right, (int) dpadSource.bottom, dpadDest);
                }
                // Crop the native counter tightly so its backing cannot cover either heart row.
                drawCapture(canvas, 25, 212, 68, 234, new RectF(page.right - 34.4f, walletTop, page.right, walletTop + 17.6f));
                drawCapture(canvas, 64, 80, 256, 210, page);
                paint.setTypeface(android.graphics.Typeface.create("serif", android.graphics.Typeface.BOLD));
                if (pageIndex == 0 && state[31] == 0) floors(canvas,0,0);
                boolean itemsPage = state[31] != 0;
                if (!itemsPage && labels.length > 7) centered(canvas, labels[7], 160, page.top - 4, Color.WHITE, 11);
                if (state[31] == 2) {
                    for (int i=0; i<12; ++i) {
                        boolean worn = ((state[35] >> (4*(i/3))) & 15) == i%3+1;
                        if (!worn && !(controllerNavigation && i == gearCell)) continue;
                        float x = 165+(i%3)*25, y = 98+(i/3)*24;
                        paint.setColor(controllerNavigation && i==gearCell ? Color.WHITE : 0xffffdc70);
                        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(1.3f);
                        canvas.drawRoundRect(new RectF(pageX(x),pageY(y),pageX(x+23),pageY(y+23)),2,2,paint);
                        paint.setStyle(Paint.Style.FILL);
                    }
                }
                if (navigating && pageIndex == 1) {
                    if (selectingTarget) centered(canvas, controllerNavigation ? "Choose a HUD slot" : "Tap a HUD slot", 160, 88, Color.WHITE, 10);
                    else if (armed >= 0) centered(canvas, "Select an item", 160, 88, Color.WHITE, 10);
                    else if (controllerNavigation) centered(canvas, "Game paused", 160, 88, Color.WHITE, 11);
                    int x = 82 + cell % 6 * 26, y = 97 + cell / 6 * 25;
                    paint.setColor(0xffffdc70); paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(1.5f);
                    canvas.drawRoundRect(new RectF(pageX(x), pageY(y), pageX(x+25), pageY(y+24)), 3, 3, paint);
                    if (selectingTarget || armed >= 0) {
                        for (int i = 0; i < 7; i++) {
                            if ((state[4] & (1 << i)) == 0 || (armed >= 0 && i != armed)) continue;
                            paint.setColor(controllerNavigation && i != target ? 0xffa8a497 : 0xffffdc70);
                            RectF bounds = slotBounds(i);
                            canvas.drawOval(bounds, paint);
                        }
                    }
                    paint.setStyle(Paint.Style.FILL);
                }
                int count = pageCount();
                float width = 304f/count;
                for (int i=0; i<count; ++i) tab(canvas, TAB_NAMES[firstPage()+i], 8+i*width, width-3, pageIndex==firstPage()+i);
            } else loadingIcon.draw(canvas);
            canvas.restore();
        }
        private void centered(Canvas canvas, String value, float x, float y, int color, float size) {
            paint.setTextAlign(Paint.Align.CENTER);
            text(canvas, value, x, y, color, size);
            paint.setTextAlign(Paint.Align.LEFT);
        }
        private void tab(Canvas canvas, String name, float x, float width, boolean selected) {
            RectF rect = new RectF(x, TAB_TOP, x + width, 286);
            paint.setColor(selected ? 0xff34435a : 0xff1b232e);
            canvas.drawRoundRect(rect, 4, 4, paint);
            paint.setColor(selected ? 0xffd8bd75 : 0xff687482);
            paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(1);
            canvas.drawRoundRect(rect, 4, 4, paint);
            paint.setStyle(Paint.Style.FILL);
            centered(canvas, name, x + width/2, 281, selected ? 0xffffe6a7 : Color.WHITE, 11);
        }
        private String floorName(int id) { return id <= 8 ? (9-id)+"F" : "B"+(id-8); }
        private boolean floors(Canvas canvas, float x, float y) {
            int count = 1;
            for (int i = 0; i < 8; ++i) if (state[41+i] != 0) ++count;
            if (count == 1) return false;
            float height = Math.min(17f, 103f / count);
            float top = 97 + (104 - count * height)/2;
            for (int slot = -1; slot < 8; ++slot) {
                if (slot >= 0 && state[41+slot] == 0) continue;
                RectF bounds = new RectF(pageX(75), pageY(top), pageX(123), pageY(top+height));
                if (canvas == null) {
                    if (bounds.contains(x,y)) { activity.dualScreenFloor(slot); return true; }
                } else {
                    boolean selected = slot == state[40];
                    paint.setColor(selected ? 0xff465970 : 0xff293342);
                    canvas.drawRoundRect(bounds.left, bounds.top+1, bounds.right, bounds.bottom-1, 3, 3, paint);
                    String label = slot < 0 ? "Live" : floorName(state[41+slot]);
                    if (slot >= 0 && slot == state[39]) label += " •";
                    centered(canvas,label,bounds.centerX(),bounds.centerY()+3,
                             selected ? 0xffffdd85 : Color.WHITE,Math.min(10f,height-1));
                }
                top += height;
            }
            return false;
        }
        private boolean turning;
        private float lastX;
        @Override public boolean onTouchEvent(MotionEvent event) {
            if (state[38] != 0) return true;
            float x = (event.getX() - left) / scale, y = (event.getY() - top) / scale;
            int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN) {
                turning = pageIndex == 2 && page.contains(x,y) && x < pageX(160);
                lastX = x;
                return true;
            }
            if (turning) {
                if (action == MotionEvent.ACTION_MOVE) {
                    activity.dualScreenRotate(Math.round((x-lastX)*420)); lastX=x;
                } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) turning=false;
                return true;
            }
            if (action != MotionEvent.ACTION_UP || sequence <= 0 || state[6] < 0) return true;
            if (y >= TAB_TOP && y <= 286 && x >= 8 && x < 312) {
                int next = firstPage() + (int)((x-8)*pageCount()/304);
                if (state[1] != 0 || next == 0) selectPage(next, false);
                return true;
            }
            if (state[1] == 0) return true;
            if (pageIndex == 2) {
                float gx = (x-pageX(164))/(pageX(189)-pageX(164));
                float gy = (y-pageY(98))/(pageY(122)-pageY(98));
                if (gx>=0 && gx<3 && gy>=0 && gy<4) {
                    gearCell=(int)gy*3+(int)gx;
                    activity.dualScreenGear(gearCell,state[6]);
                }
                return true;
            }
            if (pageIndex == 0 && floors(null,x,y)) return true;
            int slot = hitSlot(x, y);
            if (slot >= 0) {
                if (selectingTarget) { target = slot; confirm(); }
                else { setNavigating(true); armed = slot; }
                invalidate();
                return true;
            }
            if (pageIndex != 1 || !page.contains(x, y)) return true;
            x = pageSource.left + (x - page.left) * pageSource.width() / page.width();
            y = pageSource.top + (y - page.top) * pageSource.height() / page.height();
            if (x >= 82 && x < 238 && y >= 97 && y < 197) {
                int tapped = (int)((y - 97) / 25) * 6 + (int)((x - 82) / 26);
                if ((state[3] & (1 << tapped)) == 0) return true;
                setNavigating(true);
                selectingTarget = false;
                cell = tapped;
                confirm();
            }
            invalidate(); return true;
        }
    }
}
