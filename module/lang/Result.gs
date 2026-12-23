// lang/Result.gs: Result<T, E> is the standard way to report a failure without exceptions.
// Construct with Ok(value) / Err(error) (the target type decides T and E); take it apart with match.
package lang;

#[no_discard]
public enum Result<T, E> {
    Ok(T),
    Err(E),
}
