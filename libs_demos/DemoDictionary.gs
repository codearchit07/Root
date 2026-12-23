// DemoDictionary.gs — exercises lang.Dictionary<K,V> (see
// lang/Dictionary.gs), including indexer syntax: dict["key"] = value.
// Build & run:
//   gsc DemoDictionary.gs -o DemoDictionary.gsrc --project-root .
//   gsvm DemoDictionary.gsrc --project-root .
import System;
import lang;

public class DemoDictionary {
    public static fn Main(String[] args) -> int {
        Dictionary<string, int> ages = new Dictionary<string, int>();

        // Indexer syntax — this is the feature this was built for.
        ages["Alice"] = 30;
        ages["Bob"] = 25;
        ages["Carol"] = 40;

        print("Alice is " + ages["Alice"]);
        print("Bob is " + ages["Bob"]);

        ages["Alice"] = 31; // overwrite
        print("Alice is now " + ages["Alice"]);

        print("size = " + ages.Size());
        print("containsKey(Bob) = " + ages.ContainsKey("Bob"));

        ages.Remove("Bob");
        print("after remove(Bob): size = " + ages.Size()
            + ", containsKey(Bob) = " + ages.ContainsKey("Bob"));

        int carolAge = ages["Carol"];
        print("carolAge = " + carolAge);

        print("getOrDefault(Zed, -1) = " + ages.GetOrDefault("Zed", -1));
        return 0;
    }
}
