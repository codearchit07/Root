import lang;

error AppError {
    Input(String),
    Parse(int),
    Allocation,
}

fn load(int n) -> Result<int, AppError> {
    if (n == 0) return Result.Err(AppError.Allocation);
    if (n < 0) return Result.Err(AppError.Input("negative"));
    if (n > 100) return Result.Err(AppError.Parse(n));
    return Result.Ok(n * 2);
}

fn describe(AppError e) -> String {
    String s = match e {
        Input(why) => "input: " + why,
        Parse(at) => "parse: " + str(at),
        Allocation => "allocation",
    };
    return s;
}

fn main() {
    int[] inputs = [21, 0, -1, 500];
    for (int x in inputs) {
        Result<int, AppError> r = load(x);
        match r {
            Ok(v) => { print("ok", v); }
            Err(e) => { print(describe(e)); }
        }
    }
}
