// 03_arrays: arrays, literals, for-in, `in`, lang.Arrays helpers, mut & parameters.
import lang;

fn fill(mut &a: int[], v: int) { for (int i = 0; i < a.Length; i++) { a[i] = v; } }

fn main() {
    int[] nums = new int[6];
    nums[0] = 42; nums[1] = 7; nums[2] = 19; nums[3] = 3; nums[4] = 88; nums[5] = 25;
    print("before:", Arrays.Format(nums));
    Arrays.Sort(mut &nums);
    print("sorted:", Arrays.Format(nums));
    print("max", Arrays.Max(nums), "min", Arrays.Min(nums), "sum", Arrays.Sum(nums));
    print("search 19:", Arrays.BinarySearch(nums, 19));

    String[] names = ["Diana", "Bob", "Alice"];
    Arrays.Sort(mut &names);
    print(Arrays.Format(names), Arrays.Contains(names, "Bob"));
    for (String n in names) { print(n, end: " "); }
    print();
    print(20 in [10, 20, 30], 99 in [10, 20, 30]);

    int[] z = new int[3];
    fill(mut &z, 4);
    print(z[0] + z[1] + z[2], z.Length);
}
