// 10_errors: errors are values. Result<T, E> is Ok(value) or Err(error); match takes it apart. panic stops on a bug.
import lang;

class InsufficientFunds {
    public String Message;
    public int Missing;
    public InsufficientFunds(String msg, int missing) { this.Message = msg; this.Missing = missing; }
}

class Animal { public fn Speak() -> String { return "..."; } }
class Dog : Animal { public override fn Speak() -> String { return "Woof"; } }

fn withdraw(balance: int, amount: int) -> Result<int, InsufficientFunds> {
    if (amount > balance) return Err(new InsufficientFunds("not enough money", amount - balance));
    return Ok(balance - amount);
}

fn describe(Result<int, InsufficientFunds> r) -> String {
    return match r {
        Ok(left) => "left " + str(left),
        Err(e) => e.Message + ", missing " + str(e.Missing),
    };
}

fn main() {
    print(describe(withdraw(100, 30)));
    print(describe(withdraw(10, 30)));
    Result<int, InsufficientFunds> r = withdraw(5, 1);
    if (r.IsOk()) print("ok");
    Object any = new Dog();
    Animal ok = (Animal)any;                       // valid downcast Object -> Animal
    print(ok.Speak());
}
