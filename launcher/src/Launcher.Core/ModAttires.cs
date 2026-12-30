using System.Globalization;
using System.Text.RegularExpressions;

namespace WweAllStars.Launcher.Core;

/// <summary>One of a wrestler's own attires: his roster entry's id, and A for his first, B or C.</summary>
public sealed record ModAttire(int Id, char Letter)
{
    /// <summary>The attire's package without <c>.xxx</c>; its entrance package adds <c>_C</c>.</summary>
    public string Package => PackageOf(Id, Letter);

    internal static string PackageOf(int id, char letter) => string.Create(CultureInfo.InvariantCulture, $"CHR_{id}_{letter}");
}

/// <summary>An attire a Play added to a wrestler, and the mod it is from (load report).</summary>
public sealed record AddedAttire(string Package, string Original, string ModId, string ModName, string ModVersion);

/// <summary>
/// Added attires (docs/modding.md): a mod made to replace an attire can add it instead. Play writes
/// its packages renamed to a free letter into the combined content, and gives the wrestler's roster
/// entry one more attire, which the select screen offers with X. Offline only, as all content.
/// </summary>
public sealed partial class ModLibrary
{
    [GeneratedRegex(@"^CHR_(\d{3})_([ABC])(_C)?\.xxx$", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)]
    private static partial Regex AttirePackage();

    /// <summary>The attire a package is part of, or null for any other package.</summary>
    public static ModAttire? AttireOf(string packageName) =>
        AttirePackage().Match(packageName) is { Success: true } match
            ? new ModAttire(int.Parse(match.Groups[1].ValueSpan, CultureInfo.InvariantCulture), char.ToUpperInvariant(match.Groups[2].Value[0]))
            : null;

    /// <summary>
    /// The letters an attire made from <paramref name="original"/> can get. The game reads the original back
    /// from the letter (<c>src/added_attires.h</c>), as some entrances know only the wrestler's own attires:
    /// D, G, J... are from A, E, H, K... from B and F, I, L... from C.
    /// </summary>
    public static IEnumerable<char> AddedLetters(char original)
    {
        for (var letter = 'D' + (original - 'A'); letter <= 'Z'; letter += 3) yield return (char)letter;
    }

    /// <summary>
    /// Chooses whether a mod's attires replace the wrestler's own or are added to them; saved to the
    /// load-order file, so it applies at the next Play.
    /// </summary>
    /// <exception cref="LauncherException">No such mod.</exception>
    public void SetAddsAttires(string id, bool adds)
    {
        lock (_lock)
        {
            var entries = Sync();
            var index = entries.FindIndex(entry => string.Equals(entry.Id, id, StringComparison.OrdinalIgnoreCase));
            if (index < 0) throw new LauncherException($"There is no mod named {id} in {layout.ModsDirectory}.");
            entries[index] = entries[index] with { AddsAttires = adds, IsNew = false };
            LoadOrder.Write(LoadOrderPath, entries);
        }
    }

    /// <summary>
    /// Who a mod's attires are for, as the Mods page shows it: <c>Hulk Hogan, The Rock (2 attires)</c>.
    /// A wrestler the roster has no name for is given by his id.
    /// </summary>
    public string AttireWrestlers(ModInfo mod)
    {
        IReadOnlyList<RosterName>? names;
        lock (_lock) names = BaseRosterNames();
        var wrestlers = mod.Attires.GroupBy(attire => attire.Id).Select(group =>
            (names?.FirstOrDefault(name => name.Id == group.Key)?.CharacterName is { Length: > 0 } name
                ? name : string.Create(CultureInfo.InvariantCulture, $"wrestler {group.Key}"))
            + (group.Count() == 1 ? "" : string.Create(CultureInfo.InvariantCulture, $" ({group.Count()} attires)")));
        return string.Join(", ", wrestlers);
    }

    /// <summary>
    /// Puts the attires the mods add in <paramref name="files"/>, each as an attire of a free letter, and
    /// returns them for the roster and the report. The half of an attire a mod doesn't ship, its entrance
    /// package or the ring one, is the game's own, so the two always belong together.
    /// </summary>
    /// <exception cref="LauncherException">A wrestler has no letter left.</exception>
    private (List<RosterAttire> Roster, List<AddedAttire> Report) AddAttires(Dictionary<string, CombinedFile> files, List<ModInfo> mods)
    {
        var roster = new List<RosterAttire>();
        var report = new List<AddedAttire>();
        foreach (var mod in mods)
        {
            foreach (var attire in mod.AttirePackages.Select(package => AttireOf(package.Name)!).Distinct().OrderBy(attire => attire.Id).ThenBy(attire => attire.Letter))
            {
                var letter = AddedLetters(attire.Letter).FirstOrDefault(letter =>
                    !files.ContainsKey(ModAttire.PackageOf(attire.Id, letter) + ".xxx") && !_known.IsPackage(ModAttire.PackageOf(attire.Id, letter) + ".xxx"));
                if (letter == default)
                    throw new LauncherException($"{mod.Manifest!.Name} can't add its attire {attire.Package}: the game has room for " +
                        $"{AddedLetters(attire.Letter).Count()} more made from it. Turn one of those mods off, or let one replace the original.");
                var added = ModAttire.PackageOf(attire.Id, letter);
                foreach (var half in new[] { "", "_C" })
                {
                    var name = $"{attire.Package}{half}.xxx";
                    var own = mod.AttirePackages.FirstOrDefault(package => package.Name.Equals(name, StringComparison.OrdinalIgnoreCase));
                    var shipped = own is null ? files.GetValueOrDefault(name) : null;
                    var source = own?.Path ?? shipped?.Source ?? Path.Combine(CookedDirectory, name);
                    if (own is null && !File.Exists(source)) continue;
                    // A file made as another slot's holds that slot's names.
                    var madeAs = (own?.MadeAs ?? shipped?.MadeAs) is { } other ? Path.GetFileNameWithoutExtension(other)[..attire.Package.Length] : attire.Package;
                    files[$"{added}{half}.xxx"] = new(source, null, own is null ? null : mod, own?.Name) { Attire = (madeAs, added) };
                }
                roster.Add(new RosterAttire(attire.Id, attire.Letter, letter));
                report.Add(new AddedAttire(added, attire.Package, mod.Id, mod.Manifest!.Name, mod.Manifest.Version));
            }
        }
        return (roster, report);
    }
}
