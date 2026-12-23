// Helper.gs — a project-local package: every class in the `helpers` folder is
// available after `import helpers;` (see import_package_example.gs, UseWildcardExample.gs).

public class Helper {
    public Helper() = default;
    public static fn GetInstance() -> String {
        return "HelperInstance";
    }
    public static fn Square(int n) -> int {
        return n * n;
    }
}
