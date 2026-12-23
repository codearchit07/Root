// lang/Serializer.gs — object <-> JSON / binary. Driven by the runtime class and
// field tables, so no per-class code or attributes are needed.
//   JSON   : {"field":value,...}; nested objects, arrays, String, bool, char and every numeric type.
//   Binary : "GSB1" + fields in declaration order, little-endian, length-prefixed strings/arrays.
// Deserialization creates the object WITHOUT running a constructor; fields missing from the
// JSON keep their defaults. Static fields are never serialized. Cyclic graphs throw.
// Fields are written by their DECLARED type, so a subclass instance stored in a base-typed
// field loses its subclass fields.
package lang;

public static class Serializer {
    public static native fn ToJson(Object value) -> String;
    public static native fn FromJson(String typeName, String json) -> Object;
    public static native fn ToBinary(Object value) -> byte[];
    public static native fn FromBinary(String typeName, byte[] data) -> Object;
}
