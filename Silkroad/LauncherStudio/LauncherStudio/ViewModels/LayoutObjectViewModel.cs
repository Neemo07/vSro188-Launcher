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

    public LayoutObjectViewModel(LayoutObject model, Action changed) {
        Model = model;
        _changed = changed;
    }

    public int Id => Model.Id;

    public string Name {
        get => Model.Name;
        set {
            Model.Name = value;
            _changed();
            OnPropertyChanged();
            OnPropertyChanged(nameof(ListTitle));
        }
    }

    public string Asset {
        get => Model.Asset;
        set {
            Model.Asset = value;
            _changed();
            OnPropertyChanged();
        }
    }

    public int X {
        get => Model.X;
        set {
            Model.X = value;
            _changed();
            OnPropertyChanged();
            OnPropertyChanged(nameof(ListTitle));
        }
    }

    public int Y {
        get => Model.Y;
        set {
            Model.Y = value;
            _changed();
            OnPropertyChanged();
            OnPropertyChanged(nameof(ListTitle));
        }
    }

    public int Width {
        get => Model.Width;
        set {
            Model.Width = Math.Max(1, value);
            _changed();
            OnPropertyChanged();
            OnPropertyChanged(nameof(ListTitle));
        }
    }

    public int Height {
        get => Model.Height;
        set {
            Model.Height = Math.Max(1, value);
            _changed();
            OnPropertyChanged();
            OnPropertyChanged(nameof(ListTitle));
        }
    }

    public int Frames {
        get => Model.Frames;
        set {
            Model.Frames = Math.Max(1, value);
            _changed();
            OnPropertyChanged();
        }
    }

    public bool Visible {
        get => Model.Visible;
        set {
            Model.Visible = value;
            _changed();
            OnPropertyChanged();
        }
    }

    /// <summary>0 background, 1 button, 2 image, 3 gauge.</summary>
    public int KindIndex {
        get => (int)Model.Kind;
        set {
            Model.Kind = (ObjectKind)value;
            _changed();
            OnPropertyChanged();
        }
    }

    public int? SourceX {
        get => Model.SourceX;
        set {
            Model.SourceX = value;
            _changed();
            OnPropertyChanged();
        }
    }

    public int? SourceY {
        get => Model.SourceY;
        set {
            Model.SourceY = value;
            _changed();
            OnPropertyChanged();
        }
    }

    public int? SourceWidth {
        get => Model.SourceWidth;
        set {
            Model.SourceWidth = value;
            _changed();
            OnPropertyChanged();
        }
    }

    public int? SourceHeight {
        get => Model.SourceHeight;
        set {
            Model.SourceHeight = value;
            _changed();
            OnPropertyChanged();
        }
    }

    public bool HasSource {
        get => Model.HasSource;
        set {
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
