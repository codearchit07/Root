// expect-error: GS0233
class ConstMissingTypeFor { public static fn Main() { for (const i = 0; false; ) { } } }
