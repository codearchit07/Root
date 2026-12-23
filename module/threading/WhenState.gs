package threading;

// shared bookkeeping for WhenAll / WhenAny
public class WhenState {
    public int remaining;
    public Task result;
    public String first;
    public bool hasFirst;                 // `first` is only meaningful once hasFirst is true (the language has no null)
    public bool any;
    public WhenState(int n, Task result) { this.remaining = n; this.result = result; this.hasFirst = false; this.any = false; }
}
