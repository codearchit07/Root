import System;
import lang;
import io;
public class FileIo {
    static fn ReadIt(File f) {
        print(f.ReadLine());
        print(f.ReadAll());
        f.Close();
    }
    public static fn Main() {
        match File.WriteAllText("out.txt", "line1\nline2\n") {
            Ok(_) => {},
            Err(e) => print("write failed " + e),
        }
        print(File.Exists("out.txt"));
        match File.Open("out.txt", "r") {
            Ok(f) => ReadIt(f),
            Err(e) => print("open failed " + e),
        }
        match File.ReadAllText("out.txt") {
            Ok(text) => print(text),
            Err(e) => print("read failed " + e),
        }
        print(File.Exists("nope"));
        match File.Open("nope", "r") {
            Ok(f) => print("unexpected"),
            Err(e) => print("open failed"),
        }
    }
}
