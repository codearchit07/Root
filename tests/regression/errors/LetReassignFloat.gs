// expect-error: GS0201
class LetReassignFloat { public static fn Main() { let s = 12.5f; double d = 1.5; s = d; } }
