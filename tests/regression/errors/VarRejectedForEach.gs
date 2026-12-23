// expect-error: GS0007
class VarRejectedForEach { public static fn Main() { int[] xs = [1, 2]; for (var v in xs) { } } }
