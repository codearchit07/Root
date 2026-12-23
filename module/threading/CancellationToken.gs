package threading;
import lang;

public delegate void Job();

public class CancellationToken {
    public long flag;

    public CancellationToken() { this.flag = 0; }
    public CancellationToken(long flag) { this.flag = flag; }

    // the token that can never be canceled
    public static fn None() -> CancellationToken { return new CancellationToken(0); }

    public fn CanBeCanceled() -> bool { return this.flag != 0; }

    public bool IsCancellationRequested {
        get { return this.flag != 0 && Native.GetFlag(this.flag); }
    }

    // Ok(true) while running, Err(message) once cancellation was requested
    public fn Check() -> Result<bool, String> {
        if (this.flag != 0 && Native.GetFlag(this.flag)) return Err("The operation was canceled.");
        return Ok(true);
    }

    // `cb` runs (on this isolate) when the token is canceled; if it already is, it is queued right away
    public fn Register(Job cb) {
        if (this.flag == 0) return;
        if (Native.GetFlag(this.flag)) { Native.Post(cb); return; }
        CancelRegistry.Add(this.flag, cb);
    }
}
