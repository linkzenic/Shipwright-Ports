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


methods = method('public boolean dispatchKeyEvent(') + '\n' + method('public boolean dispatchGenericMotionEvent(')
harness = r'''
class InputDevice { static final int SOURCE_GAMEPAD = 0x401, SOURCE_JOYSTICK = 0x1000010; }
class KeyEvent {
    static final int ACTION_DOWN = 0, ACTION_UP = 1, KEYCODE_BUTTON_SELECT = 109, KEYCODE_BACK = 4;
    int action, key;
    KeyEvent(int action, int key) { this.action = action; this.key = key; }
    int getAction() { return action; }
    int getKeyCode() { return key; }
    int getRepeatCount() { return 0; }
    int getSource() { return InputDevice.SOURCE_GAMEPAD; }
}
class MotionEvent { float axis; MotionEvent(float axis) { this.axis = axis; } }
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
    }
}
'''.replace('METHODS', methods)
path = args.scratch / 'RouteCheck.java'
path.write_text(harness)
subprocess.run(['javac', '-d', str(args.scratch), str(path)], check=True)
subprocess.run(['java', '-cp', str(args.scratch), 'RouteCheck'], check=True)
print('PASS: held-button release, stick neutral, menu isolation and return to gameplay')
