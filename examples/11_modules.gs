// 11_modules: import a package (a folder), imported fields and statics, namespaced calls (. and ::).
import helpers;
import imported_fields_demo;

fn main() {
    print(Helper.GetInstance(), Helper.Square(6));

    Test t1 = new Test(10);
    Test t2 = new Test(20);
    t1.Hello();
    print(t1.Value, t2.Value, t1.GetSecret(), Test.Counter);

    print("Math.Sqrt(81.0) =", Math.Sqrt(81.0), "| Math::Pow(2.0, 5.0) =", Math::Pow(2.0, 5.0));
}
