// SomeModule.gs — upgrades.md TODO 2 test fixture.
//
// Physical file/folder don't need to match the namespace name for
// project-local 'import' resolution (only the DOTTED PATH given to
// 'import' matters, resolved relative to --project-root) — this file
// sits at examples/imported_fields_demo/SomeModule.gs and is reached
// via `import imported_fields_demo;`.
package imported_fields_demo;

public class Test {
    public int Value;
    private int secret;
    public static int Counter = 0;
    private static int hiddenCounter = 0;

    public Test(int v) {
        this.Value = v;
        this.secret = v * 2;
        Test.Counter = Test.Counter + 1;
    }

    public fn Hello() {
        print("hello, value=" + this.Value);
    }

    private fn HiddenHelper() {
        print("should not be reachable from outside");
    }

    public fn GetSecret() -> int {
        return this.secret;
    }
}
