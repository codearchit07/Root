import System;
import lang;
import json;
public class JsonRoundTrip {
    static fn Show(JsonValue v) {
        print(v.GetType());
        print(v.GetObject("a").AsNumber());
        JsonValue arr = v.GetObject("b");
        print(arr.Length() + " " + arr.GetArray(0).AsBool() + " " + arr.GetArray(1).GetType());
        print(arr.GetArray(2).AsString());
        print(v.GetObject("c").GetObject("d").AsNumber());
        print(v.HasObject("zz"));
        print(Json.Stringify(v));
    }
    public static fn Main() {
        match Json.Parse("{\"a\": 1.5, \"b\": [true, null, \"x\\ny\\u0041\"], \"c\": {\"d\": -2e2}}") {
            Ok(v) => Show(v),
            Err(e) => print("unexpected: " + e),
        }
        match Json.Parse("{bad") {
            Ok(x) => print("unexpected"),
            Err(e) => print("parse error caught"),
        }
    }
}
