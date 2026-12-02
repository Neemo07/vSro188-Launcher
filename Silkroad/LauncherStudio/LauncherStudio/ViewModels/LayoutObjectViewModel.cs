using LauncherStudio.Models;

namespace LauncherStudio.ViewModels;

/// <summary>
/// Wraps a <see cref="LayoutObject"/> for the canvas and property editor.
/// Every setter writes straight through to the model and raises the
/// owner's re-render callback.
/// </summary>
public sealed class LayoutObjectViewModel : ObservableObject {
    public LayoutObject Model { get; }
    private readonly Action _changed;
    private readonly Action<string>? _beginUndo;

    public LayoutObjectViewModel(LayoutObject model, Action changed,
                                 Action<string>? beginUndo = null) {
        Model = model;
        _changed = changed;
        _beginUndo = beginUndo;
    }

    /// <summary>Snapshots the pre-edit state (property edits coalesce by tag).</summary>
    private void Checkpoint(string field) => _beginUndo?.Invoke($"{Model.Id}:{field}");

    public int Id => Model.Id;

    public string Name {
        get => Model.Name;
        set {
            Checkpoint(nameof(Name));
            Model.Name = value;
            _changed();
            OnPropertyChanged();
            OnPropertyChanged(nameof(ListTitle));
        }
    }

    public string Asset {
        get => Model.Asset;
        set {
            Checkpoint(nameof(Asset));
            Model.Asset = value;
            _changed();
            OnPropertyChanged();
        }
    }

    public int X {
        get => Model.X;
        set {
            Checkpoint(nameof(X));
            Model.X = value;
            _changed();
            OnPropertyChanged();
            OnPropertyChanged(nameof(ListTitle));
        }
    }

    public int Y {
        get => Model.Y;
        set {
            Checkpoint(nameof(Y));
            Model.Y = value;
            _changed();
            OnPropertyChanged();
            OnPropertyChanged(nameof(ListTitle));
        }
    }

    public int Width {
        get => Model.Width;
        set {
            Checkpoint(nameof(Width));
            Model.Width = Math.Max(1, value);
            _changed();
            OnPropertyChanged();
            OnPropertyChanged(nameof(ListTitle));
        }
    }

    public int Height {
        get => Model.Height;
        set {
            Checkpoint(nameof(Height));
            Model.Height = Math.Max(1, value);
            _changed();
            OnPropertyChanged();
            OnPropertyChanged(nameof(ListTitle));
        }
    }

    public int Frames {
        get => Model.Frames;
        set {
            Checkpoint(nameof(Frames));
            Model.Frames = Math.Max(1, value);
            _changed();
            OnPropertyChanged();
        }
    }

    public bool Visible {
        get => Model.Visible;
        set {
            Checkpoint(nameof(Visible));
            Model.Visible = value;
            _changed();
            OnPropertyChanged();
        }
    }

    /// <summary>0 background, 1 button, 2 image, 3 gauge.</summary>
    public int KindIndex {
        get => (int)Model.Kind;
        set {
            Checkpoint(nameof(KindIndex));
            Model.Kind = (ObjectKind)value;
            _changed();
            OnPropertyChanged();
        }
    }

    public int? SourceX {
        get => Model.SourceX;
        set {
            Checkpoint(nameof(SourceX));
            Model.SourceX = value;
            _changed();
            OnPropertyChanged();
        }
    }

    public int? SourceY {
        get => Model.SourceY;
        set {
            Checkpoint(nameof(SourceY));
            Model.SourceY = value;
            _changed();
            OnPropertyChanged();
        }
    }

    public int? SourceWidth {
        get => Model.SourceWidth;
        set {
            Checkpoint(nameof(SourceWidth));
            Model.SourceWidth = value;
            _changed();
            OnPropertyChanged();
        }
    }

    public int? SourceHeight {
        get => Model.SourceHeight;
        set {
            Checkpoint(nameof(SourceHeight));
            Model.SourceHeight = value;
            _changed();
            OnPropertyChanged();
        }
    }

    public bool HasSource {
        get => Model.HasSource;
        set {
            Checkpoint(nameof(HasSource));
            if (value) {
                Model.SourceX ??= 0;
                Model.SourceY ??= 0;
                Model.SourceWidth ??= Model.Width;
                Model.SourceHeight ??= Model.Height;
            } else {
                Model.SourceX = null;
                Model.SourceY = null;
                Model.SourceWidth = null;
                Model.SourceHeight = null;
            }
            _changed();
            OnPropertyChanged();
            OnPropertyChanged(nameof(SourceX));
            OnPropertyChanged(nameof(SourceY));
            OnPropertyChanged(nameof(SourceWidth));
            OnPropertyChanged(nameof(SourceHeight));
        }
    }

    public string ListTitle => $"{Model.Name} - {Model.Width}x{Model.Height} @ {Model.X},{Model.Y}";

    private bool _isSelected;

    public bool IsSelected {
        get => _isSelected;
        set => Set(ref _isSelected, value);
    }
}
