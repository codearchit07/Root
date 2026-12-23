// lang/Base64.gs — RFC 4648 Base64 for byte[] and String (UTF-8 bytes).
package lang;

public static class Base64 {
    private static String Alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";   // static field initializer

    public static fn Encode(byte[] data) -> String {
        String r = "";
        int n = data.Length;
        int i = 0;
        while (i < n) {
            int b0 = data[i] & 255;
            int b1 = 0;
            int b2 = 0;
            if (i + 1 < n) b1 = data[i + 1] & 255;
            if (i + 2 < n) b2 = data[i + 2] & 255;
            int v = (b0 << 16) | (b1 << 8) | b2;
            r = r + Base64.Alphabet.substringRange((v >> 18) & 63, ((v >> 18) & 63) + 1);
            r = r + Base64.Alphabet.substringRange((v >> 12) & 63, ((v >> 12) & 63) + 1);
            if (i + 1 < n) r = r + Base64.Alphabet.substringRange((v >> 6) & 63, ((v >> 6) & 63) + 1); else r = r + "=";
            if (i + 2 < n) r = r + Base64.Alphabet.substringRange(v & 63, (v & 63) + 1); else r = r + "=";
            i = i + 3;
        }
        return r;
    }

    public static fn EncodeString(String s) -> String {
        byte[] b = new byte[s.Length()];
        for (int i = 0; i < s.Length(); i++) { b[i] = (byte)s.CharAt(i); }
        return Base64.Encode(b);
    }

    public static fn Decode(String text) -> Result<byte[], String> {
        int count = 0;
        for (int i = 0; i < text.Length(); i++) { if (text.CharAt(i) != '=') count++; }
        int outLen = (count * 6) / 8;
        byte[] r = new byte[outLen];
        int acc = 0;
        int bits = 0;
        int o = 0;
        for (int i = 0; i < text.Length(); i++) {
            char c = text.CharAt(i);
            if (c == '=') break;
            int v = Base64.Alphabet.IndexOf(text.substringRange(i, i + 1));
            if (v < 0) return Err("Base64: invalid character at " + str(i));
            acc = (acc << 6) | v;
            bits = bits + 6;
            if (bits >= 8) {
                bits = bits - 8;
                if (o < outLen) { r[o] = (byte)((acc >> bits) & 255); o++; }
            }
        }
        return Ok(r);
    }
}
