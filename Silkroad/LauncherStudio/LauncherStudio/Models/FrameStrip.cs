using System.Buffers.Binary;

namespace LauncherStudio.Models;

public enum StripDirection {
    Single,
    Horizontal,
    Vertical,
}

/// <summary>
/// Slices frame strips exactly like the launcher's
/// <c>CDIB::LoadFrameFromMemory</c> / <c>LoadVerticalFrameFromMemory</c>:
/// frames divide the width (horizontal) or the height (vertical) evenly.
/// </summary>
public static class FrameStrip {
    public static BmpImage Slice(BmpImage source, int frame, int frames,
                                 StripDirection direction) {
        if (frames <= 0) {
            throw new ArgumentOutOfRangeException(nameof(frames), "no frames");
        }
        if (frame < 0 || frame >= frames) {
            throw new ArgumentOutOfRangeException(nameof(frame),
                $"frame {frame} of {frames}");
        }
        if (frames == 1 || direction == StripDirection.Single) {
            return source;
        }
        switch (direction) {
            case StripDirection.Horizontal:
                if (source.Width % frames != 0) {
                    throw new BmpFormatException(
                        $"width {source.Width} does not divide into {frames} frames");
                }
                return source.Crop(frame * source.Width / frames, 0,
                                   source.Width / frames, source.Height);
            case StripDirection.Vertical:
                if (source.Height % frames != 0) {
                    throw new BmpFormatException(
                        $"height {source.Height} does not divide into {frames} frames");
                }
                return source.Crop(0, frame * source.Height / frames,
                                   source.Width, source.Height / frames);
            default:
                throw new ArgumentOutOfRangeException(nameof(direction));
        }
    }

    /// <summary>
    /// Frame count and direction the launcher uses for an asset, or 1/single
    /// when the asset is a plain image. Derived from the reconstructed
    /// launcher's asset loads (BSClientDlg.cpp, Dialogs.cpp).
    /// </summary>
    public static (int Frames, StripDirection Direction) LayoutFor(string assetName) {
        return assetName switch {
            "option.dat" or "guide.dat" or "movie.dat" or "exit.dat" or
            "start.dat" or "scroll_up.dat" or "scroll_down.dat" or
            "homepage_1.dat" or "homepage_2.dat" or "homepage_3.dat"
                => (3, StripDirection.Horizontal),
            "new_scroll_down.dat" => (3, StripDirection.Vertical),
            "soundbox.dat" => (2, StripDirection.Horizontal),
            _ => (1, StripDirection.Single),
        };
    }
}
