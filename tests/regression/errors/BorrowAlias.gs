// expect-error: GS0221
class Player { public int Hp = 1; }
class BorrowAlias {
    public static fn Main() {
        Player p = new Player();
        Player p2 = p;
        mut &int a = mut &p.Hp;
        mut &int b = mut &p2.Hp;
    }
}
