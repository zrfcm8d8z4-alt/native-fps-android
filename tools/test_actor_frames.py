"""Exercise the renderer's real frame-switching methods without Android."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "app/src/main/java/ru/district/game/MainActivity.java").read_text()
start = source.index("    private int motionFrame(")
end = source.index("    private final float[] npcCarSin", start)
methods = source[start:end]
assert "setFrame(tm,0,playerFrame);" in source
harness = """
import java.util.Arrays;
public class ActorFrameCheck {
    private final int[][] animatedFrames = new int[6][9], motionFrames = new int[6][31];
    private final float[] tempMatrix = new float[16];
    DECLARATION
    static class Matrix {
        static void setIdentityM(float[] m, int offset) { Arrays.fill(m, 0); }
        static void translateM(float[] m, int offset, float x, float y, float z) { m[13] = y; }
    }
    static class TransformManager {
        final float[] y = new float[300];
        TransformManager() { Arrays.fill(y, Float.NaN); }
        int getInstance(int entity) { return entity; }
        void setTransform(int entity, float[] m) { y[entity] = m[13]; }
    }
    METHODS
    void verify(TransformManager tm, int actor, int frame) {
        setFrame(tm, actor, frame);
        for (int i=0; i<(actor==0?31:17); i++) {
            float expected = i==frame ? 0f : -100f;
            if (tm.y[motionFrame(actor,i)] != expected)
                throw new AssertionError("Wrong visibility for actor " + actor + " frame " + i);
        }
    }
    public static void main(String[] args) {
        ActorFrameCheck a = new ActorFrameCheck();
        for (int actor=0; actor<6; actor++)
            for (int frame=0; frame<31; frame++) {
                int id=1+actor*40+frame;
                if(frame<9) a.animatedFrames[actor][frame]=id;
                else a.motionFrames[actor][frame]=id;
            }
        TransformManager tm = new TransformManager();
        for (int actor=0; actor<6; actor++) {
            a.verify(tm, actor, -1);
            a.verify(tm, actor, 8);
            for (int frame=0; frame<(actor==0?31:17); frame++) a.verify(tm, actor, frame);
            a.verify(tm, actor, -1);
            a.verify(tm, actor, 8);
        }
        System.out.println("PASS: character motion frame visibility");
    }
}
"""
declaration = next(line for line in source.splitlines() if "private final int[] visibleFrame=" in line)
harness = harness.replace("DECLARATION", declaration).replace("METHODS", methods)
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / "ActorFrameCheck.java"
    path.write_text(harness)
    subprocess.run(["java", str(path)], check=True)
