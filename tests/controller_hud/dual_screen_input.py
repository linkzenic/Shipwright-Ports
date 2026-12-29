"""Check the production Android dispatch paths across lower-panel input capture."""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser()
parser.add_argument('--scratch', type=Path, required=True)
args = parser.parse_args()
args.scratch.mkdir(parents=True, exist_ok=True)
source = (root / 'Android/app/src/main/java/com/dishii/soh/MainActivity.java').read_text()


def method(signature):
    start = source.index(signature)
    end = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end].replace('android.view.InputDevice.', 'InputDevice.')


methods = '\n'.join(method(signature) for signature in (
    'private void settingsTriggers(',
    'public boolean dispatchKeyEvent(',
    'public boolean dispatchGenericMotionEvent(',
))
harness = r'''
class InputDevice { static final int SOURCE_GAMEPAD = 0x401, SOURCE_JOYSTICK = 0x1000010; }
class KeyEvent {
    static final int KEYCODE_BUTTON_L2 = 104, KEYCODE_BUTTON_R2 = 105;
    static final int ACTION_DOWN = 0, ACTION_UP = 1, KEYCODE_BUTTON_SELECT = 109, KEYCODE_BACK = 4;
    int action, key;
    KeyEvent(int action, int key) { this.action = action; this.key = key; }
    int getAction() { return action; }
    int getKeyCode() { return key; }
    int getRepeatCount() { return 0; }
    int getSource() { return InputDevice.SOURCE_GAMEPAD; }
}
class MotionEvent {
    static final int ACTION_MOVE = 2, AXIS_X = 0, AXIS_Z = 11, AXIS_LTRIGGER = 17,
                     AXIS_RTRIGGER = 18, AXIS_GAS = 22, AXIS_BRAKE = 23;
    final float axis;
    final float[] axes = new float[24];
    MotionEvent(float axis) { this.axis = axes[AXIS_X] = axis; }
    boolean isFromSource(int source) { return source == InputDevice.SOURCE_JOYSTICK; }
    int getActionMasked() { return ACTION_MOVE; }
    float getAxisValue(int index) { return axes[index]; }
}
class Parent {
    int held = 0; float axis = 0;
    public boolean dispatchKeyEvent(KeyEvent event) {
        int mask = 1 << (event.getKeyCode() % 16);
        if (event.getAction() == KeyEvent.ACTION_DOWN) held |= mask;
        else held &= ~mask;
        return true;
    }
    public boolean dispatchGenericMotionEvent(MotionEvent event) { axis = event.axis; return true; }
}
class Panel {
    boolean capture;
    boolean key(KeyEvent event) { return capture; }
    boolean motion(MotionEvent event) { return capture; }
}
public class RouteCheck extends Parent {
    Panel dualScreen = new Panel();
    boolean touchControlsMenuVisible, leftTriggerHeld, rightTriggerHeld;
    float leftX, rightX;
    int previousPage, nextPage;
    void nativeMenuStick(float x, float right) { leftX = x; rightX = right; }
    boolean nativeSettingsShortcut(int key) {
        if (!touchControlsMenuVisible) return false;
        if (key == KeyEvent.KEYCODE_BUTTON_L2) previousPage++;
        else if (key == KeyEvent.KEYCODE_BUTTON_R2) nextPage++;
        else return false;
        return true;
    }
    int menuOpens;
    void nativeGamepadBackPressed() { menuOpens++; }
    METHODS
    static void require(boolean value) { if (!value) throw new AssertionError(); }
    public static void main(String[] args) {
        RouteCheck app = new RouteCheck();
        app.dispatchKeyEvent(new KeyEvent(0, 96));
        require(app.held == 1);
        app.dispatchGenericMotionEvent(new MotionEvent(.8f));
        app.dualScreen.capture = true;
        app.dispatchKeyEvent(new KeyEvent(1, 96));
        require(app.held == 0); // A held before opening the panel must be released in SDL.
        app.dispatchKeyEvent(new KeyEvent(0, 97));
        require(app.held == 0); // New panel actions never become gameplay button presses.
        app.dispatchKeyEvent(new KeyEvent(1, 97));
        app.dispatchGenericMotionEvent(new MotionEvent(0));
        require(app.axis == 0); // Returning the navigation stick to neutral must reach SDL.
        app.dispatchKeyEvent(new KeyEvent(0, 109));
        require(app.menuOpens == 0);
        app.dispatchKeyEvent(new KeyEvent(1, 109));
        app.dualScreen.capture = false;
        app.dispatchKeyEvent(new KeyEvent(0, 96));
        require(app.held == 1); // Normal gameplay resumes after leaving the panel.
        app.dispatchKeyEvent(new KeyEvent(0, 109));
        require(app.menuOpens == 1);

        app = new RouteCheck();
        MotionEvent motion = new MotionEvent(.4f);
        motion.axes[MotionEvent.AXIS_Z] = -.7f;
        motion.axes[MotionEvent.AXIS_BRAKE] = .8f;
        motion.axes[MotionEvent.AXIS_RTRIGGER] = .9f;
        app.dispatchGenericMotionEvent(motion);
        require(!app.leftTriggerHeld && !app.rightTriggerHeld);
        app.touchControlsMenuVisible = true;
        app.dispatchGenericMotionEvent(motion);
        require(app.leftX == .4f && app.rightX == -.7f);
        app.dispatchGenericMotionEvent(motion);
        require(app.previousPage == 1 && app.nextPage == 1); // No repeats while held.
        app.dispatchGenericMotionEvent(new MotionEvent(0));
        require(app.leftX == 0 && app.rightX == 0);
        require(!app.leftTriggerHeld && !app.rightTriggerHeld);
        app.dispatchKeyEvent(new KeyEvent(0, KeyEvent.KEYCODE_BUTTON_R2));
        require(app.nextPage == 2 && app.held == 0); // Consumed by settings, not gameplay.
    }
}
'''.replace('METHODS', methods)
path = args.scratch / 'RouteCheck.java'
path.write_text(harness)
subprocess.run(['javac', '-d', str(args.scratch), str(path)], check=True)
subprocess.run(['java', '-cp', str(args.scratch), 'RouteCheck'], check=True)
print('PASS: panel isolation, gameplay return, both sticks and trigger shortcuts')
