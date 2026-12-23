// expect-error: GS0201
class ConstMismatchDouble { public static fn Main() { double d = 9.81; const g: int = d; } }
