import System;
class CharPrint {
    static fn Next(char c) -> char { return (char)(c + 1); }
    public static fn Main() {
        char ch = 'Z';
        print("char=" + ch);
        print('Q');
        char[] cs = ['a', 'b'];
        print("arr " + cs[0] + cs[1]);
        print(Next('A'));
        int code = 'A';
        print(code);
        print(ch + 1);
        print('e' in "Hello");
    }
}
