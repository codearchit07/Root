// DemoList.gs — exercises lang.List<T> (see lang/List.gs).
// Build & run:
//   gsc DemoList.gs -o DemoList.gsrc --project-root .
//   gsvm DemoList.gsrc --project-root .
import System;
import lang;

public class DemoList {
    public static fn Main(String[] args) -> int {
        List<int> nums = new List<int>();
        for (int i = 0; i < 6; i++) nums.Add(i * 10);

        print("size = " + nums.Size());
        print("nums[2] = " + nums[2]);

        nums[2] = 999;
        print("after nums[2] = 999: " + nums[2]);

        nums.InsertAt(0, -1);
        print("after insertAt(0,-1): first=" + nums.First() + " size=" + nums.Size());

        int removed = nums.RemoveAt(nums.Size() - 1);
        print("removed last = " + removed + ", new last = " + nums.Last());

        print("contains(999) = " + nums.Contains(999));
        print("indexOf(999) = " + nums.IndexOf(999));

        List<String> names = new List<String>();
        names.Add("Alice");
        names.Add("Bob");
        names.Add("Carol");
        print("names: " + names[0] + ", " + names[1] + ", " + names[2]);
        return 0;
    }
}
