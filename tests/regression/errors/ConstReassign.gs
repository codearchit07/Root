// expect-error: Assignment to const variable
class ConstReassign { public static fn Main() { const a: int = 1; a = 2; } }
