// io/File.gs — file I/O, implemented by the VM itself (src/gs_io.cpp).
// Nothing to load: File talks to the VM directly.
package io;
import lang;


public class File {
    // Natives implemented by the VM itself (src/gs_io.cpp): no plugin and no System.load.
    internal static native fn NativeOpen(String path, String mode) -> long;
    internal static native fn NativeClose(long handle);
    internal static native fn NativeReadByte(long handle) -> int;       // -1 at EOF
    internal static native fn NativeWriteByte(long handle, int b);
    internal static native fn NativeReadLine(long handle) -> String;     // "" at EOF
    internal static native fn NativeReadAll(long handle) -> String;
    internal static native fn NativeWriteString(long handle, String s);
    internal static native fn NativeEof(long handle) -> bool;
    internal static native fn NativeExists(String path) -> bool;

    private long handle;
    private bool isOpen;

    // mode: "r" (read), "w" (write, truncate), "a" (append), "r+"/"w+" etc.
    // — passed straight through to the native fopen()-backed layer.
    private File(long handle) {
        this.handle = handle;
        this.isOpen = true;
    }

    // Ok(file), or Err(message) when the file cannot be opened
    public static fn Open(String path, String mode) -> Result<File, String> {
        long h = File.NativeOpen(path, mode);
        if (h == 0) return Err("failed to open '" + path + "' (mode " + mode + ")");
        return Ok(new File(h));
    }

    public static fn Exists(String path) -> bool {
        return File.NativeExists(path);
    }

    public fn Close() {
        if (!this.isOpen) return;
        File.NativeClose(this.handle);
        this.isOpen = false;
    }

    public fn Eof() -> bool {
        return File.NativeEof(this.handle);
    }

    // upgrades.md: readByte() previously returned int; this is a small
    // continuation of item 3 (missed there) matching writeByte's byte
    // signature. -1 (EOF sentinel) still fits fine, since byte is signed.
    public fn ReadByte() -> byte {
        return (byte)File.NativeReadByte(this.handle);
    }

    public fn WriteByte(byte b) {
        File.NativeWriteByte(this.handle, b);
    }

    // Reads up to `count` bytes, returning a byte[] shorter than `count`
    // only at end-of-file (stops early at EOF rather than padding with
    // zeros). Reads one byte at a time via the existing nativeReadByte —
    // simplest correct implementation on top of the current native
    // surface (no new native entry point needed); a bulk native read
    // could speed this up later without changing this signature.
    public fn ReadBytes(int count) -> byte[] {
        byte[] tmp = new byte[count];
        int n = 0;
        while (n < count) {
            int b = File.NativeReadByte(this.handle);
            if (b < 0) break; // EOF
            tmp[n] = (byte)b;
            n = n + 1;
        }
        if (n == count) return tmp;
        byte[] out = new byte[n];
        for (int i in 0..n) {
            out[i] = tmp[i];
        }
        return out;
    }

    // Writes every byte in `bytes`, in order.
    public fn WriteBytes(byte[] bytes) {
        int n = bytes.Length();
        for (int i in 0..n) {
            File.NativeWriteByte(this.handle, bytes[i]);
        }
    }

    // Returns "" at end of file (use eof() to distinguish that from a
    // genuinely blank line if it matters to the caller).
    public fn ReadLine() -> String {
        return File.NativeReadLine(this.handle);
    }

    public fn ReadAll() -> String {
        return File.NativeReadAll(this.handle);
    }

    // Reads every remaining byte until EOF. Same one-byte-at-a-time
    // approach as readBytes(count) (see its comment), just without a
    // caller-supplied count — grows a doubling buffer instead.
    public fn ReadAllBytes() -> byte[] {
        int cap = 4096;
        byte[] buf = new byte[cap];
        int n = 0;
        while (true) {
            int b = File.NativeReadByte(this.handle);
            if (b < 0) break;
            if (n == cap) {
                int newCap = cap * 2;
                byte[] grown = new byte[newCap];
                for (int i in 0..n) {
                    grown[i] = buf[i];
                }
                buf = grown;
                cap = newCap;
            }
            buf[n] = (byte)b;
            n = n + 1;
        }
        if (n == cap) return buf;
        byte[] out = new byte[n];
        for (int i in 0..n) {
            out[i] = buf[i];
        }
        return out;
    }

    public fn Write(String s) {
        File.NativeWriteString(this.handle, s);
    }

    public fn WriteLine(String s) {
        File.NativeWriteString(this.handle, s + "\n");
    }

    // ── One-shot static convenience helpers ───────────────────────────
    public static fn ReadAllText(String path) -> Result<String, String> {
        return match File.Open(path, "r") {
            Ok(f) => Ok(File.ReadAndClose(f)),
            Err(e) => Err(e),
        };
    }

    private static fn ReadAndClose(File f) -> String {
        String s = f.ReadAll();
        f.Close();
        return s;
    }

    public static fn ReadAllBytesFrom(String path) -> Result<byte[], String> {
        return match File.Open(path, "r") {
            Ok(f) => Ok(File.ReadBytesAndClose(f)),
            Err(e) => Err(e),
        };
    }

    private static fn ReadBytesAndClose(File f) -> byte[] {
        byte[] b = f.ReadAllBytes();
        f.Close();
        return b;
    }

    public static fn WriteAllText(String path, String contents) -> Result<bool, String> {
        return match File.Open(path, "w") {
            Ok(f) => File.WriteAndClose(f, contents),
            Err(e) => Err(e),
        };
    }

    private static fn WriteAndClose(File f, String contents) -> Result<bool, String> {
        f.Write(contents);
        f.Close();
        return Ok(true);
    }
}
