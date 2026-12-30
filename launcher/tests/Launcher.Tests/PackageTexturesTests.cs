using System.Buffers.Binary;
using System.Text;
using WweAllStars.Launcher.Core;

namespace WweAllStars.Launcher.Tests;

/// <summary>
/// A texture saved in one format and labelled as another comes out in stripes (issue #21): the
/// mod library finds it by the size of its data, and Play corrects the label.
/// </summary>
public sealed class PackageTexturesTests : IDisposable
{
    private const byte Argb8 = 2, G8 = 3, Dxt1 = 5, Dxt3 = 6, Dxt5 = 7;

    private readonly string _root = Directory.CreateTempSubdirectory("wwe-package-textures-").FullName;
    private readonly PortableLayout _layout;
    private readonly FakeLinker _linker = new();

    private static readonly KnownGameFiles Known = new(["CHR_101_A.xxx", "CHR_101_B.xxx", "UI_SHELL.xxx"]);

    public PackageTexturesTests() => _layout = new PortableLayout(Path.Combine(_root, "launcher"));

    public void Dispose() => Directory.Delete(_root, recursive: true);

    private static byte[] Package(byte format, int bytesPerBlock, string compression = "None", string madeAs = "CHR_101_A") =>
        new TestPackage
        {
            Compressed = Enum.Parse<TestPackage.Compression>(compression),
            MadeAs = madeAs,
            Texture = ("CapTexture_Diffuse", format, bytesPerBlock),
        }.Bytes();

    private static IReadOnlyList<MislabelledTexture> Find(byte[] package) => PackageTextures.Find(Ue3Package.Unpacked(package));

    [Theory]
    [InlineData(Dxt1, 16, Dxt5)] // the reporter's stripes
    [InlineData(Dxt5, 8, Dxt1)]
    [InlineData(Argb8, 16, Dxt5)]
    [InlineData(Argb8, 8, Dxt1)]
    [InlineData(Dxt5, 64, Argb8)]
    public void A_texture_stored_in_another_format_than_it_states_is_found(byte stated, int bytesPerBlock, byte stored)
    {
        var texture = Assert.Single(Find(Package(stated, bytesPerBlock)));

        Assert.Equal("CapTexture_Diffuse", texture.Name);
        Assert.Equal(stored, texture.Format);
    }

    [Theory]
    [InlineData(Dxt1, 8)]
    [InlineData(Dxt3, 16)]
    [InlineData(Dxt5, 16)]
    [InlineData(Argb8, 64)]
    [InlineData(G8, 8)] // a format the check does not know proves nothing
    [InlineData(Dxt1, 32)] // a size no known format has
    public void A_texture_that_is_right_or_cant_be_judged_is_left_alone(byte stated, int bytesPerBlock) =>
        Assert.Empty(Find(Package(stated, bytesPerBlock)));

    [Fact]
    public void A_damaged_texture_is_left_to_the_other_checks()
    {
        var package = Package(Dxt1, 16);

        Assert.Empty(PackageTextures.Find(package[..^20]));
        Assert.Empty(PackageTextures.Find(package[..40]));
    }

    private void InstalledMod(string fileName, byte[] package, string area = "packages")
    {
        var folder = Path.Combine(_layout.ModsDirectory, "Aj Styles");
        Directory.CreateDirectory(Path.Combine(folder, area));
        File.WriteAllText(Path.Combine(folder, ModLibrary.ManifestFileName),
            "name = \"Aj Styles\"\nversion = \"1.0\"\ngame = \"TU2\"\nkind = \"cosmetic\"\n");
        File.WriteAllBytes(Path.Combine(folder, area, fileName), package);
        File.WriteAllText(Path.Combine(_layout.ModsDirectory, ModLibrary.LoadOrderFileName), "on | Aj Styles\r\n");
        Directory.CreateDirectory(_layout.UpdateDataDirectory);
        File.WriteAllText(Path.Combine(_layout.UpdateDataDirectory, "PatchTOC.txt"), "458752 0 0 .\\UI_SHELL.xxx 0 \r\n");
        File.WriteAllText(Path.Combine(_layout.UpdateDataDirectory, "UI_SHELL.xxx"), "tu2 shell");
    }

    private ModLibrary Library() => new(_layout, Known, _linker, new FakeRecycleBin());

    [Theory]
    [InlineData("None")]
    [InlineData("Chunks")]
    [InlineData("TwoChunks")]
    [InlineData("WholeFile")]
    public void Play_writes_a_copy_with_the_label_corrected_and_says_so(string compression)
    {
        var sent = Package(Dxt1, 16, compression);
        InstalledMod("CHR_101_A.xxx", sent);
        var library = Library();

        var mod = Assert.Single(library.List());
        var prepared = library.PrepareForPlay(_layout.UpdateDataDirectory, online: false);

        Assert.Empty(mod.Problems);
        Assert.Equal(["CHR_101_A.xxx has a texture saved in another format than it says (CapTexture_Diffuse); the launcher corrects it."], mod.Notes);
        var written = Path.Combine(prepared.UpdateDataRoot, "CHR_101_A.xxx");
        // The one byte and nothing else.
        var (before, after) = (Ue3Package.Unpacked([.. sent]), Ue3Package.Unpacked(File.ReadAllBytes(written)));
        var label = Assert.Single(PackageTextures.Find(before)).FormatAt;
        before[label] = Dxt5;
        Assert.Equal(before, after);
        Assert.DoesNotContain(_linker.Links, link => link.Link == written);
        Assert.Equal(sent, File.ReadAllBytes(Path.Combine(_layout.ModsDirectory, "Aj Styles", "packages", "CHR_101_A.xxx")));
        Assert.Contains($"{new FileInfo(written).Length} 0 0 .\\CHR_101_A.xxx 0 ", File.ReadAllText(Path.Combine(prepared.UpdateDataRoot, "PatchTOC.txt")));
    }

    [Fact]
    public void A_renamed_package_is_corrected_too()
    {
        InstalledMod("CHR_101_A.xxx", Package(Dxt1, 16, "Chunks", madeAs: "CHR_101_B"));
        var library = Library();

        Assert.Equal(2, Assert.Single(library.List()).Notes.Count);
        var written = Path.Combine(library.PrepareForPlay(_layout.UpdateDataDirectory, online: false).UpdateDataRoot, "CHR_101_A.xxx");

        using (var stream = File.OpenRead(written)) Assert.Null(PackageOrigin.Check(stream, "CHR_101_A.xxx", Known.IsPackage));
        Assert.Empty(PackageTextures.CheckFile(written));
    }

    [Fact]
    public void A_new_wrestlers_package_is_corrected_in_the_combined_content()
    {
        InstalledMod("CHR_120_A.xxx", Package(Dxt1, 16, "Chunks", madeAs: "CHR_120_A"), area: "content");
        var library = Library();

        library.PrepareForPlay(_layout.UpdateDataDirectory, online: false);

        var written = Assert.Single(Directory.EnumerateFiles(_layout.Root, "CHR_120_A.xxx", SearchOption.AllDirectories),
            path => !path.StartsWith(_layout.ModsDirectory, StringComparison.Ordinal));
        Assert.Empty(PackageTextures.CheckFile(written));
    }

    [Fact]
    public void A_file_that_changed_is_checked_again()
    {
        var path = Path.Combine(_root, "CHR_101_A.xxx");
        File.WriteAllBytes(path, Package(Dxt1, 8));
        Assert.Empty(PackageTextures.CheckFile(path));

        File.WriteAllBytes(path, Package(Dxt1, 16));

        Assert.Single(PackageTextures.CheckFile(path));
    }

    [Fact]
    public void No_disc_texture_disagrees_with_its_label()
    {
        var disc = PackageOriginTests.Disc;
        Assert.SkipUnless(Directory.Exists(disc), "the disc's CookedXenon is not in assets/");

        var wrong = Directory.EnumerateFiles(disc, "*.xxx", SearchOption.AllDirectories).AsParallel().WithDegreeOfParallelism(4)
            .Where(path => PackageTextures.CheckFile(path).Count > 0).Select(Path.GetFileName).ToList();

        Assert.Empty(wrong);
    }

    [Fact]
    public void A_relabelled_disc_attire_gets_its_own_bytes_back()
    {
        var path = Path.Combine(PackageOriginTests.Disc, "CHR_101_A.xxx");
        Assert.SkipUnless(File.Exists(path), "the disc's CookedXenon is not in assets/");
        var original = Ue3Package.Unpacked(File.ReadAllBytes(path));
        var broken = (byte[])original.Clone();
        // The diffuse map is the first DXT1 texture: its Format tag (type, size 1, index 0), then the byte.
        byte[] tag = [0, 0, 0, NameIndex(original, "ByteProperty"), 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, Dxt1];
        broken[original.AsSpan().IndexOf(tag) + 16] = Dxt5;

        Assert.Equal(Dxt1, Assert.Single(PackageTextures.Find(broken)).Format);
        PackageTextures.Correct(broken);

        Assert.Equal(original, broken);
    }

    /// <summary>A name's place in the name table, which starts after the summary of an expanded disc package.</summary>
    private static byte NameIndex(byte[] package, string name)
    {
        var p = BinaryPrimitives.ReadInt32BigEndian(package.AsSpan(37)); // after the folder name "None", the flags and the name count
        for (byte i = 0; ; i++)
        {
            var length = BinaryPrimitives.ReadInt32BigEndian(package.AsSpan(p));
            if (Encoding.Latin1.GetString(package, p + 4, length - 1) == name) return i;
            p += 4 + length + 8;
        }
    }
}
