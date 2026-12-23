import lang;

fn div(int a, int b) -> Result<int, String> {
    if (b == 0) return Err("division by zero");
    return Ok(a / b);
}

fn describe(Result<int, String> r) -> String {
    return match r {
        Ok(v) => "ok " + str(v),
        Err(e) => "err " + e,
    };
}

fn main() {
    Result<int, String> r = div(10, 2);
    int n = match r {
        Ok(value) => value,
        Err(error) => -1,
    };
    print(n);
    Result<int, String> bad = div(1, 0);
    match bad {
        Ok(value) => print("value", value),
        Err(error) => print("Error", error, file: system.stdout),
    }
    print(describe(r), describe(bad));
    print(r.IsOk(), bad.IsErr());
}
