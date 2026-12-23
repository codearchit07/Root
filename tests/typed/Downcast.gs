import lang;

class Animal { public fn Speak() -> String { return "..."; } }
class Dog : Animal { public override fn Speak() -> String { return "Woof"; } public fn Fetch() -> String { return "fetched"; } }
class Cat : Animal { public override fn Speak() -> String { return "Meow"; } }

fn describe(Animal a) -> String {
    Dog d = (Dog)a;
    return d.Fetch();
}

fn main() {
    Object any = new Dog();
    Animal ok = (Animal)any;
    print(ok.Speak());
    Animal a = new Dog();
    print(describe(a));
    Animal c = new Cat();
    print("before");
    print(describe(c));
    print("never");
}
