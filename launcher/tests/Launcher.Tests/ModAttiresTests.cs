using System.Text;
using WweAllStars.Launcher.Core;

namespace WweAllStars.Launcher.Tests;

/// <summary>
/// A mod made to replace an attire, added to the wrestler instead (docs/modding.md, "Added
/// attires"): the player's choice, the packages and the roster Play writes, and the online rule.
/// </summary>
public sealed class ModAttiresTests : IDisposable
{
    private readonly string _root = Directory.CreateTempSubdirectory("wwe-mod-attires-").FullName;
    private readonly PortableLayout _layout;
    private const string Roster = "CombinedGlobalCharacters.xxx";
    private const string A = "CHR_110_A.xxx";
    private const string AEntrance = "CHR_110_A_C.xxx";

    public ModAttiresTests()
    {
        _layout = new PortableLayout(_root);
        Directory.CreateDirectory(Cooked);
        File.WriteAllBytes(Path.Combine(Cooked, Roster), TestRosterPackage.Bytes());
    }

    public void Dispose() => Directory.Delete(_root, recursive: true);

    private string Cooked => Path.Combine(_layout.GameDataDirectory, "Game", "CookedXenon");
    private string Combined => Path.Combine(_layout.UserDataDirectory, "0000000000000000", "54510866", "00000002", ModLibrary.CombinedContentName);

    private ModLibrary Library() =>
        new(_layout, new KnownGameFiles(["Engine.xxx", "UI_SHELL.xxx", A, AEntrance]), new FakeLinker(), new FakeRecycleBin());

    private string Tu2()
    {
        Directory.CreateDirectory(_layout.UpdateDataDirectory);
        File.WriteAllText(Path.Combine(_layout.UpdateDataDirectory, "PatchTOC.txt"), "");
        return _layout.UpdateDataDirectory;
    }

    private static byte[] Attire(string name, params string[] more) => new TestPackage { MadeAs = name, ExtraNames = [.. more] }.Bytes();

    private void Mod(string id, params (string Name, byte[] Bytes)[] packages)
    {
        var folder = Path.Combine(_layout.ModsDirectory, id);
        Directory.CreateDirectory(Path.Combine(folder, "packages"));
        File.WriteAllText(Path.Combine(folder, ModLibrary.ManifestFileName), $"name = \"{id}\"\nversion = \"1.0\"\ngame = \"TU2\"\nkind = \"cosmetic\"\n");
        foreach (var (name, bytes) in packages) File.WriteAllBytes(Path.Combine(folder, "packages", name), bytes);
    }

    private ModLibrary LibraryWithAdded(params string[] ids)
    {
        var library = Library();
        library.List();
        foreach (var id in ids)
        {
            library.SetEnabled(id, true);
            library.SetAddsAttires(id, true);
        }
        return library;
    }

    private string[] Models() => [.. RosterWriter.ReadEntry(File.ReadAllBytes(Path.Combine(Combined, Roster)), 110)
        .Where(value => value.Key.StartsWith("CostumesArray.", StringComparison.Ordinal)).Select(value => $"{value.Key}={value.Value}")];

    private string TextOf(string name) => Encoding.Latin1.GetString(File.ReadAllBytes(Path.Combine(Combined, name)));

    [Fact]
    public void An_attire_mod_replaces_the_original_until_the_player_adds_it()
    {
        Mod("Gold", (A, Attire("CHR_110_A")));
        var library = Library();

        var mod = Assert.Single(library.List());
        Assert.Equal([new ModAttire(110, 'A')], mod.Attires);
        Assert.False(mod.AddsAttires);
        Assert.Equal([A], mod.OverlayPackages.Select(package => package.Name));
        Assert.Equal(ModKind.Cosmetic, mod.Kind);

        library.SetAddsAttires("Gold", true);

        mod = Assert.Single(Library().List());
        Assert.True(mod.AddsAttires);
        Assert.Empty(mod.OverlayPackages);
        Assert.Equal(ModKind.Gameplay, mod.Kind);
        Assert.Equal("Declared cosmetic, but it adds attires, which is offline only.", mod.ForcedGameplayReason);
        Assert.Equal("Offline only: added attires are left out of online play.", ModOnlineRule.KindLine(mod, online: false));
        Assert.Equal("Million Dollar Man", library.AttireWrestlers(mod));
        Assert.Contains("off | Gold | add attires", File.ReadAllText(Path.Combine(_layout.ModsDirectory, ModLibrary.LoadOrderFileName)));

        library.SetAddsAttires("Gold", false);
        Assert.False(Assert.Single(library.List()).AddsAttires);
    }

    [Fact]
    public void Play_writes_the_attire_under_a_free_letter_and_gives_the_wrestler_one_more()
    {
        Mod("Gold", (A, Attire("CHR_110_A")), (AEntrance, Attire("CHR_110_A_C", "CHR_110_A", "CHR_110_Alt")));

        var prepared = LibraryWithAdded("Gold").PrepareForPlay(Tu2(), online: false);

        Assert.Equal(["CostumesArray.0.Model=CHR_110_A.Meshes.CHR_110_A", "CostumesArray.1.Model=CHR_110_D.Meshes.CHR_110_D"], Models());
        Assert.DoesNotContain("CHR_110_A", TextOf("CHR_110_D.xxx"));
        // The entrance package takes textures from the other, so both names change; a longer name is another thing.
        var entrance = TextOf("CHR_110_D_C.xxx");
        Assert.Contains("CHR_110_D_C\0", entrance);
        Assert.Contains("CHR_110_D\0", entrance);
        Assert.Contains("CHR_110_Alt\0", entrance);
        Assert.Contains(@".\CHR_110_D.xxx 0", File.ReadAllText(Path.Combine(Combined, "DLCTOC.txt")));
        // The game's own files stay in use.
        Assert.Equal(_layout.UpdateDataDirectory, prepared.UpdateDataRoot);
        Assert.False(File.Exists(Path.Combine(Combined, A)));
        Assert.Contains("mod 1: Gold 1.0 (Gold): CHR_110_A.xxx, CHR_110_A_C.xxx", prepared.Report.Lines());
        Assert.Contains("attire: CHR_110_D added beside CHR_110_A by Gold 1.0 (Gold)", prepared.Report.Lines());
    }

    [Fact]
    public void Two_mods_for_one_attire_are_both_added_and_do_not_clash()
    {
        Mod("Blue", (A, Attire("CHR_110_A")));
        Mod("Gold", (A, Attire("CHR_110_A")));
        var library = LibraryWithAdded("Blue", "Gold");

        library.PrepareForPlay(Tu2(), online: false);

        Assert.Equal(["CostumesArray.0.Model=CHR_110_A.Meshes.CHR_110_A", "CostumesArray.1.Model=CHR_110_D.Meshes.CHR_110_D",
            "CostumesArray.2.Model=CHR_110_G.Meshes.CHR_110_G"], Models());
        Assert.Empty(library.Conflicts());
    }

    [Fact]
    public void The_half_a_mod_does_not_ship_is_the_games_own()
    {
        File.WriteAllBytes(Path.Combine(Cooked, AEntrance), Attire("CHR_110_A_C", "CHR_110_A"));
        Mod("Gold", (A, Attire("CHR_110_A")));

        LibraryWithAdded("Gold").PrepareForPlay(Tu2(), online: false);

        Assert.Contains("CHR_110_D_C\0", TextOf("CHR_110_D_C.xxx"));
        Assert.Contains("CHR_110_D\0", TextOf("CHR_110_D_C.xxx"));
    }

    [Fact]
    public void The_half_taken_from_another_mod_is_renamed_from_what_it_was_made_as()
    {
        var content = Path.Combine(_layout.UserDataDirectory, "0000000000000000", "54510866", "00000002", DlcLibrary.Pack1FileName);
        var headers = Path.Combine(_layout.UserDataDirectory, "0000000000000000", "54510866", "Headers", "00000002");
        Directory.CreateDirectory(content);
        Directory.CreateDirectory(headers);
        File.WriteAllBytes(Path.Combine(content, AEntrance), Attire("CHR_110_A_C", "CHR_110_A"));
        File.WriteAllBytes(Path.Combine(headers, DlcLibrary.Pack1FileName + ".header"), [9]);
        Mod("Entrance", (AEntrance, Attire("CHR_110_B_C")));
        Mod("Gold", (A, Attire("CHR_110_A")));
        var library = new ModLibrary(_layout, new KnownGameFiles([A, AEntrance, "CHR_110_B_C.xxx"]), new FakeLinker(), new FakeRecycleBin());
        library.List();
        library.SetEnabled("Entrance", true);
        library.SetEnabled("Gold", true);
        library.SetAddsAttires("Gold", true);

        library.PrepareForPlay(Tu2(), online: false);

        Assert.Contains("CHR_110_D_C\0", TextOf("CHR_110_D_C.xxx"));
        Assert.DoesNotContain("CHR_110_B", TextOf("CHR_110_D_C.xxx"));
    }

    [Fact]
    public void Online_play_leaves_an_added_attire_out()
    {
        Mod("Gold", (A, Attire("CHR_110_A")));

        var report = LibraryWithAdded("Gold").PrepareForPlay(Tu2(), online: true).Report;

        Assert.Empty(report.Used);
        Assert.Equal("Gold", Assert.Single(report.LeftOut).Id);
        Assert.False(Directory.Exists(Combined));
    }

    [Fact]
    public void Replacing_again_removes_the_added_attire()
    {
        Mod("Gold", (A, Attire("CHR_110_A")));
        var library = LibraryWithAdded("Gold");
        library.PrepareForPlay(Tu2(), online: false);

        library.SetAddsAttires("Gold", false);
        var prepared = library.PrepareForPlay(Tu2(), online: false);

        Assert.False(Directory.Exists(Combined));
        Assert.True(File.Exists(Path.Combine(prepared.UpdateDataRoot, A)));
    }

    [Fact]
    public void A_ninth_attire_made_from_one_original_is_refused_by_name()
    {
        var ids = Enumerable.Range(1, 9).Select(i => $"Look {i}").ToArray();
        foreach (var id in ids) Mod(id, (A, Attire("CHR_110_A")));

        var error = Assert.Throws<LauncherException>(() => LibraryWithAdded(ids).PrepareForPlay(Tu2(), online: false));

        Assert.StartsWith("Look 9 can't add its attire CHR_110_A: the game has room for 8 more made from it.", error.Message);
    }

    [Theory]
    [InlineData('A', "DGJMPSVY")]
    [InlineData('B', "EHKNQTWZ")]
    [InlineData('C', "FILORUX")]
    public void The_letter_tells_the_game_the_original(char original, string letters) => // tests/core/test_added_attires.cpp
        Assert.Equal(letters, string.Concat(ModLibrary.AddedLetters(original)));

    [Theory]
    [InlineData("CHR_110_A.xxx", 110, 'A')]
    [InlineData("chr_205_b_c.XXX", 205, 'B')]
    [InlineData("CHR_Physics.xxx", 0, ' ')]
    [InlineData("CHR_110_AB.xxx", 0, ' ')]
    public void Only_a_wrestlers_own_attire_packages_count(string name, int id, char letter) =>
        Assert.Equal(id == 0 ? null : new ModAttire(id, letter), ModLibrary.AttireOf(name));
}
