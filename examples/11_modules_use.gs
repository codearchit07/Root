// 11_modules_use: `use Class::*` brings a class's static members into scope. (AutoImport/ shows package auto-import.)
import helpers;
use Helper::*;

fn main() {
    print(GetInstance(), Square(7));
}
