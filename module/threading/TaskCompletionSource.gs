package threading;

// Lets code that is not async produce a Task by hand: complete it with SetResult / SetError.
public class TaskCompletionSource<T> {
    private Task<T> task;
    public TaskCompletionSource() { this.task = new Task<T>(); }
    public Task<T> Task { get { return this.task; } }
    public fn SetResult(T value) { this.task.SetResult(value); }
    public fn SetError(String msg) { this.task.SetError(msg); }
    public fn SetCanceled() { this.task.SetCanceled(); }
}
