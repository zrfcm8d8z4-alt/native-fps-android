"""Exercise the renderer's real frame-switching method without Android."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "app/src/main/java/ru/district/game/MainActivity.java").read_text()
start = source.index("    private void setFrame(")
opening = source.index("{", start)
depth = 1
end = opening + 1
while depth:
    depth += (source[end] == "{") - (source[end] == "}")
    end += 1
method = source[start:end]
assert "setFrame(tm,0,playerFrame);" in source, "Player must use frame switching"
harness = """
import java.util.Arrays;
public class ActorFrameCheck {
    private final int[][] animatedFrames = new int[6][9];
    private final float[] tempMatrix = new float[16];
    DECLARATION
    static class Matrix {
        static void setIdentityM(float[] m, int offset) { Arrays.fill(m, 0); }
        static void translateM(float[] m, int offset, float x, float y, float z) { m[13] = y; }
    }
    static class TransformManager {
        final float[] y = new float[55];
        TransformManager() { Arrays.fill(y, Float.NaN); }
        int getInstance(int entity) { return entity; }
        void setTransform(int entity, float[] m) { y[entity] = m[13]; }
    }
    METHOD
    void verify(TransformManager tm, int actor, int frame) {
        setFrame(tm, actor, frame);
        for (int i=0; i<9; i++) {
            float expected = i==frame ? 0f : -100f;
            if (tm.y[animatedFrames[actor][i]] != expected)
                throw new AssertionError("Wrong visibility for actor " + actor + " frame " + i);
        }
    }
    public static void main(String[] args) {
        ActorFrameCheck a = new ActorFrameCheck();
        for (int actor=0; actor<6; actor++)
            for (int frame=0; frame<9; frame++) a.animatedFrames[actor][frame]=1+actor*9+frame;
        TransformManager tm = new TransformManager();
        for (int actor=0; actor<6; actor++) {
            a.verify(tm, actor, -1);
            a.verify(tm, actor, 8);
            for (int frame=0; frame<8; frame++) a.verify(tm, actor, frame);
            a.verify(tm, actor, -1);
            a.verify(tm, actor, 8);
            a.verify(tm, actor, 8);
        }
        System.out.println("PASS: all six actors show at most one gait frame, including crouch transitions");
    }
}
"""
declaration = next(line for line in source.splitlines() if "private final int[] visibleFrame=" in line)
harness = harness.replace("DECLARATION", declaration).replace("METHOD", method)
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / "ActorFrameCheck.java"
    path.write_text(harness)
    subprocess.run(["java", str(path)], check=True)
