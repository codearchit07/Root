// expect-error: GS0222
class Player { public int Hp = 1; }
class BorrowSharedThenMut {
    public static fn Main() {
        Player p = new Player();
        &int a = &p.Hp;
        mut &int b = mut &p.Hp;
    }
}
