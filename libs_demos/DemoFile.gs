// DemoFile.gs — exercises io.File (see io/File.gs), including its
// static { System.load("io"); } block — the library loads exactly
// once, lazily, the first time File is actually used.
// Build & run (needs libio.so — see io/io_native_plugin.cpp for how to
// build it, and put it wherever gsvm's cwd can find it):
//   gsc DemoFile.gs -o DemoFile.gsrc --project-root .
//   gsvm DemoFile.gsrc --project-root .
import System;
import io;

public class DemoFile {
    public static fn Main(String[] args) -> int {
        String path = "/tmp/gs_demo_file.txt";

        File.WriteAllText(path, "line one\nline two\nline three\n");
        print("exists = " + File.Exists(path));

        String all = File.ReadAllText(path);
        print("--- full contents ---");
        print(all);

        File f = new File(path, "r");
        print("--- reading line by line ---");
        while (!f.Eof()) {
            String line = f.ReadLine();
            print("> " + line);
        }
        f.Close();

        print("missing file exists = " + File.Exists("/tmp/definitely_not_here_xyz.txt"));

        // ── byte-level API (Byte type + readBytes/writeBytes) ──────────
        String bpath = "/tmp/gs_demo_file_bytes.bin";
        File wf = new File(bpath, "w");
        byte[] toWrite = new byte[4];
        toWrite[0] = (byte)10;
        toWrite[1] = (byte)20;
        toWrite[2] = (byte)30;
        toWrite[3] = (byte)40;
        wf.WriteBytes(toWrite);
        wf.WriteByte((byte)99);
        wf.Close();

        File rf = new File(bpath, "r");
        byte[] got = rf.ReadBytes(5);
        print("--- byte round-trip ---");
        for (int i in 0..got.Length()) {
            print("byte[" + i + "] = " + got[i]);
        }
        byte[] pastEof = rf.ReadBytes(10);
        print("bytes read past EOF = " + pastEof.Length());
        rf.Close();

        return 0;
    }
}
