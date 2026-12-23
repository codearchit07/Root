// DemoStringbuilder.gs — exercises lang.StringBuilder (see
// lang/StringBuilder.gs).
// Build & run:
//   gsc DemoStringbuilder.gs -o DemoStringbuilder.gsrc --project-root .
//   gsvm DemoStringbuilder.gsrc --project-root .
import System;
import lang;

public class DemoStringbuilder {
    public static fn Main(String[] args) -> int {
        StringBuilder sb = new StringBuilder();
        sb.Append("Hello").Append(", ").Append("World").AppendInt(42).Append("!");
        print(sb.ToString());
        print("length = " + sb.Length());

        sb.Clear();
        sb.AppendLine("first line");
        sb.AppendLine("second line");
        sb.Append("no newline at end");
        print(sb.ToString());
        return 0;
    }
}
