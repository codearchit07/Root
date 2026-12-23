// 04_classes: ctors (auto default), fields, static, properties, private, inheritance, abstract, overloading,
// default + named arguments, nested classes, @inline, object literals.
class Counter {
    public int Value = 0;
    public fn Increment() { this.Value = this.Value + 1; }
}
class NamedCounter : Counter { public String Label = "unnamed"; }

class Account {
    public String Owner;
    private int balance;
    public static int Opened = 0;
    public Account(String owner, int initial) { this.Owner = owner; this.balance = initial; Account.Opened++; }
    public fn Balance() -> int { return this.balance; }
    public fn Deposit(int amount) { this.balance += amount; }
}

class Temp {
    public int Id;
    public Temp(int id) { this.Id = id; }
    public ~Temp() { Account.Opened--; }          // destructor: runs when the object is collected
}

class User {
    private int age;
    public String Name { get; set; } = "unnamed";
    public int Version { get; } = 1;
    public int Age {
        get { return age; }
        set { if (value < 0) { age = 0; } else { age = value; } }
    }
    public bool IsAdult { get { return Age >= 18; } }
}

abstract class Shape {
    public abstract fn Area() -> int;
    public fn Describe() -> String { return "area=" + Area(); }
}
class Square : Shape {
    int s;
    public Square(int s) { this.s = s; }
    public override fn Area() -> int { return s * s; }
}
class Rect : Shape {
    int w; int h;
    public Rect(int w, int h) { this.w = w; this.h = h; }
    public override fn Area() -> int { return w * h; }
}

class Calc {
    public static fn Add(int a, int b) -> int { return a + b; }
    public static fn Add(int a, int b, int c) -> int { return a + b + c; }
    @inline
    public static fn Twice(int a) -> int { return a * 2; }
}

class Player {
    public String Name; public int Hp; public int Mp;
    public Player(String name = "Unnamed", int hp = 100, int mp = 50) { this.Name = name; this.Hp = hp; this.Mp = mp; }
    public fn Describe(String prefix = ">>", bool loud = false) -> String {
        String s = prefix + " " + this.Name + " hp=" + this.Hp + " mp=" + this.Mp;
        return loud ? s + "!!!" : s;
    }
}

class Building {
    public int Floors;
    public Building(int f) { this.Floors = f; }
    public class Room {
        public String Name;
        public Room(String n) { this.Name = n; }
    }
}

class Person { public int Age; public String Name; public Person() = default; }

fn main() {
    Counter c = new Counter(); c.Increment(); c.Increment();
    NamedCounter nc = new NamedCounter(); nc.Increment();
    print(c.Value, nc.Label, nc.Value);

    Account a = new Account("Nic", 100); a.Deposit(50);
    print(a.Owner, a.Balance(), Account.Opened);

    User u = new User(); u.Age = -5; print(u.Name, u.Version, u.Age, u.IsAdult);
    u.Age += 20; u.Name = "Ann"; print(u.Name, u.Age, u.IsAdult);

    Shape[] shapes = [new Square(3), new Rect(2, 5)];
    for (Shape s in shapes) { print(s.Describe()); }

    print(Calc.Add(2, 3), Calc.Add(2, 3, 4), Calc.Twice(21));
    print(new Player().Describe());
    print(new Player("Alice", 200).Describe());
    print(new Player(hp: 999).Describe());
    print(new Player(name: "Zed", mp: 10).Describe(loud: true));

    Building b = new Building(3);
    Building.Room r = new Building.Room("Lobby");
    print(b.Floors, r.Name);

    Person p = new Person{1, "Alice"};
    Person q = new Person{Name: "Charlie", Age: 3};
    print(p.Name, p.Age, q.Name, q.Age);
}
