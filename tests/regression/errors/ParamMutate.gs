// expect-error: GS0226
class Player { public int Hp = 1; }
class ParamMutate {
    static fn Hurt(Player p) { p.Hp = 0; }
    public static fn Main() { }
}
