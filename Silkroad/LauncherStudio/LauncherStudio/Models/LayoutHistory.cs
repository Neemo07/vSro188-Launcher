namespace LauncherStudio.Models;

/// <summary>
/// Snapshot undo/redo over <see cref="LayoutDocument"/>s. The caller scopes
/// checkpoints to gestures (a drag pushes once, not per delta) and tags
/// property edits so rapid keystrokes on one field coalesce into a single
/// undo entry.
/// </summary>
public sealed class LayoutHistory {
    private const int Limit = 100;
    private static readonly TimeSpan CoalesceWindow = TimeSpan.FromMilliseconds(800);

    private readonly List<LayoutDocument> _undo = [];
    private readonly List<LayoutDocument> _redo = [];
    private string? _lastTag;
    private DateTime _lastTime;

    public bool CanUndo => _undo.Count > 0;
    public bool CanRedo => _redo.Count > 0;

    /// <summary>Drops both stacks, e.g. when a different archive is loaded.</summary>
    public void Clear() {
        _undo.Clear();
        _redo.Clear();
        _lastTag = null;
    }

    /// <summary>Commits an already-taken snapshot (a gesture's pending one).</summary>
    public void Commit(LayoutDocument snapshot) {
        _undo.Add(snapshot);
        if (_undo.Count > Limit) {
            _undo.RemoveAt(0);
        }
        _redo.Clear();
        _lastTag = null;
    }

    /// <summary>Takes a snapshot of the current state. Coalesced tags within
    /// the window reuse the previous snapshot instead of stacking one.</summary>
    public void Checkpoint(LayoutDocument current, string tag, bool coalesce) {
        if (coalesce && tag == _lastTag &&
            DateTime.UtcNow - _lastTime < CoalesceWindow) {
            _lastTime = DateTime.UtcNow;
            return;
        }
        Commit(current.Clone());
        _lastTag = coalesce ? tag : null;
        _lastTime = DateTime.UtcNow;
    }

    public LayoutDocument? Undo(LayoutDocument current) {
        if (_undo.Count == 0) {
            return null;
        }
        var state = _undo[^1];
        _undo.RemoveAt(_undo.Count - 1);
        _redo.Add(current.Clone());
        _lastTag = null;
        return state;
    }

    public LayoutDocument? Redo(LayoutDocument current) {
        if (_redo.Count == 0) {
            return null;
        }
        var state = _redo[^1];
        _redo.RemoveAt(_redo.Count - 1);
        _undo.Add(current.Clone());
        if (_undo.Count > Limit) {
            _undo.RemoveAt(0);
        }
        _lastTag = null;
        return state;
    }
}
