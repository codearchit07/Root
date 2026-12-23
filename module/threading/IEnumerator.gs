package threading;
import lang;

public class IEnumerator {
    public native fn MoveNext() -> bool;
    public native fn GetCurrent() -> Object;
    public Object Current { get { return this.GetCurrent(); } }
}
