using System.Buffers.Binary;
using System.Collections.Concurrent;

namespace WweAllStars.Launcher.Core;

/// <summary>
/// A <c>Texture2D</c> whose picture data is not in the format its <c>Format</c> property states.
/// <see cref="FormatAt"/> is the property's byte in the expanded package, <see cref="Format"/> what it should hold.
/// </summary>
public sealed record MislabelledTexture(string Name, int FormatAt, byte Format);

/// <summary>
/// Finds and corrects textures saved in one format and labelled as another (issue #21): DXT5
/// data in a texture that says DXT1 loads, and the wrestler comes out in stripes. The game and
/// the GPU trust the label, so only the package can be put right.
/// </summary>
/// <remarks>
/// The proof is the data's size: a level whose sides are whole multiples of 128 has no padding,
/// so its size gives its bits per pixel. None of the disc's 10,024 textures disagrees with its label.
/// </remarks>
public static class PackageTextures
{
    // EPixelFormat in this engine version. DXT3 stores as much as DXT5, and no disc texture uses it.
    private const byte Argb8 = 2, Dxt1 = 5, Dxt3 = 6, Dxt5 = 7;
    private const int StoredElsewhere = 1; // bulk data flag: the data is in another file
    private const int UnpaddedSide = 128;

    private static readonly ConcurrentDictionary<string, (long Size, DateTime Written, IReadOnlyList<MislabelledTexture> Found)> Checked = new();

    /// <summary>
    /// The mislabelled textures of the package at <paramref name="path"/>, remembered until the
    /// file changes. Empty when it can't be read as a package: other checks report that.
    /// </summary>
    public static IReadOnlyList<MislabelledTexture> CheckFile(string path)
    {
        var info = new FileInfo(path);
        if (Checked.TryGetValue(path, out var last) && last.Size == info.Length && last.Written == info.LastWriteTimeUtc) return last.Found;
        IReadOnlyList<MislabelledTexture> found;
        try
        {
            found = Find(Ue3Package.Unpacked(File.ReadAllBytes(path)));
        }
        catch (InvalidDataException)
        {
            found = [];
        }
        Checked[path] = (info.Length, info.LastWriteTimeUtc, found);
        return found;
    }

    /// <summary>The Mods tab's note for a package whose labels Play corrects.</summary>
    internal static string Note(string fileName, IReadOnlyList<MislabelledTexture> found)
    {
        var names = string.Join(", ", found.Select(texture => texture.Name));
        return found.Count == 1
            ? $"{fileName} has a texture saved in another format than it says ({names}); the launcher corrects it."
            : $"{fileName} has {found.Count} textures saved in another format than they say ({names}); the launcher corrects them.";
    }

    /// <summary>Corrects the labels in an expanded package, in place; nothing moves.</summary>
    public static void Correct(byte[] data)
    {
        foreach (var texture in Find(data)) data[texture.FormatAt] = texture.Format;
    }

    /// <summary>The mislabelled textures of an expanded package. A texture that does not read as one is left alone.</summary>
    public static IReadOnlyList<MislabelledTexture> Find(byte[] data)
    {
        var found = new List<MislabelledTexture>();
        try
        {
            var reader = new PackageBytes(data);
            var summary = Ue3Summary.Read(reader);
            if (summary.NameCount < 0 || summary.ImportCount < 0) return found;
            var names = Ue3Summary.Names(reader, summary.NameCount, summary.NameOffset, out _);
            var texture2D = names.IndexOf("Texture2D");
            if (texture2D < 0) return found;
            bool IsTexture(int classIndex) => classIndex < 0 && -(long)classIndex <= summary.ImportCount
                && I32(data, summary.ImportOffset + (-classIndex - 1) * 28 + 20) == texture2D;

            var p = summary.ExportOffset;
            for (var i = 0; i < summary.ExportCount; i++)
            {
                var entry = p;
                p += 40; // up to the component map
                p += 4 + I32(data, p) * 12 + 4; // component map, export flags
                p += 4 + I32(data, p) * 4 + 16; // generation net objects, package GUID
                if (p <= entry) return found;
                if (!IsTexture(I32(data, entry))) continue;
                var (name, number) = (I32(data, entry + 12), I32(data, entry + 16));
                if (Read(data, I32(data, entry + 36), I32(data, entry + 32), names) is (var at, var format))
                    found.Add(new MislabelledTexture(number == 0 ? names[name] : $"{names[name]}_{number - 1}", at, format));
            }
        }
        catch (Exception error) when (error is ArgumentException or IndexOutOfRangeException or OverflowException)
        {
            // Not laid out as the game's packages are: leave what could not be read alone.
        }
        return found;
    }

    /// <summary>Where one texture's label is and what it should be; null when it is right, or nothing proves it wrong.</summary>
    private static (int At, byte Format)? Read(byte[] data, int offset, int size, List<string> names)
    {
        if (offset < 0 || size < 0 || (long)offset + size > data.Length) return null;
        var body = data.AsSpan(offset, size);
        var p = 0;
        var formatAt = -1;
        while (true)
        {
            var name = names[I32(body, p)];
            p += 8;
            if (name == "None") break;
            var type = names[I32(body, p)];
            var length = I32(body, p + 8);
            if (length < 0) return null;
            p += 16;
            if (type == "StructProperty") p += 8; // struct name
            if (name == "Format" && type == "ByteProperty" && length == 1) formatAt = p;
            p += type == "BoolProperty" ? 4 : length;
        }
        if (formatAt < 0 || BytesPerBlock(body[formatAt]) is not { } stated) return null;

        SkipBulk(body, ref p); // the source art, empty in a cooked package
        var levels = I32(body, p);
        p += 4;
        int? stored = null;
        for (var level = 0; level < levels; level++)
        {
            var bytes = SkipBulk(body, ref p);
            var (width, height) = (I32(body, p), I32(body, p + 4));
            p += 8;
            if (width < UnpaddedSide || height < UnpaddedSide || width % UnpaddedSide != 0 || height % UnpaddedSide != 0) continue;
            var blocks = (long)width * height / 16;
            if (bytes % blocks != 0) return null;
            var perBlock = (int)(bytes / blocks);
            // Every level that can tell has to say the same.
            if (stored is { } other && other != perBlock) return null;
            stored = perBlock;
        }
        if (stored is null || stored == stated) return null;
        return stored switch
        {
            8 => (offset + formatAt, Dxt1),
            16 => (offset + formatAt, Dxt5),
            64 => (offset + formatAt, Argb8),
            _ => null,
        };
    }

    private static int? BytesPerBlock(byte format) => format switch
    {
        Dxt1 => 8,
        Dxt3 or Dxt5 => 16,
        Argb8 => 64,
        _ => null,
    };

    /// <summary>Passes a bulk data block {flags, size, size on disk, file offset}, data; returns its size expanded.</summary>
    private static int SkipBulk(ReadOnlySpan<byte> body, ref int p)
    {
        var (flags, bytes, onDisk) = (I32(body, p), I32(body, p + 4), I32(body, p + 8));
        if (onDisk < 0 || bytes < 0) throw new ArgumentException("negative bulk size");
        p += 16 + ((flags & StoredElsewhere) != 0 ? 0 : onDisk);
        return bytes;
    }

    private static int I32(ReadOnlySpan<byte> data, int at) => BinaryPrimitives.ReadInt32BigEndian(data.Slice(at, 4));
}
