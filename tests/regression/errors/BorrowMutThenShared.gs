// expect-error: GS0223
class Player { public int Hp = 1; }
class BorrowMutThenShared {
    public static fn Main() {
        Player p = new Player();
        mut &int a = mut &p.Hp;
        &int b = &p.Hp;
    }
}
