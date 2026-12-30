#!/usr/bin/env python3
"""Writes recomplauncher.json, which RecompLauncher reads to set the game up and show its settings.

    python scripts/recomplauncher_json.py           # write it
    python scripts/recomplauncher_json.py --check   # exit 1 when it is out of date

The settings come from launcher/src/Launcher.Core/SettingsSchema.json, so run this after
scripts/export-settings-schema.ps1. The format: https://recomplauncher.com/sdk-files/guide.md
"""

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCHEMA = ROOT / "launcher/src/Launcher.Core/SettingsSchema.json"
KEY_BINDS = ROOT / "launcher/src/Launcher.Core/KeyBinds.cs"
OUTPUT = ROOT / "recomplauncher.json"

# The page's rows, top to bottom: (heading, settings a player often changes, the rest). The rest
# sits behind Show Advanced Options. A setting missing here and in LEFT_OUT stops the script.
PAGE = [
    ("Display", ["fullscreen", "present_allow_overscan_cutoff", "user_language"],
     ["present_vsync", "vblank_follows_display"]),
    ("Graphics", ["graphics_preset", "wwe_120fps_matches", "wwe_native_renderer"],
     ["wwe_native_resolution_scale", "wwe_native_cas", "wwe_native_anisotropy", "wwe_native_color_mode",
      "wwe_60fps_entrances"]),
    ("Controls", ["wwe_vibration_mode"], ["wwe_vibration_strength", "mnk_mode"]),
    ("Gameplay", ["wwe_unlock_everything", "wwe_skip_startup_logos"],
     ["wwe_short_loading_screens", "audio_mute", "wwe_cheat_infinite_finishers", "wwe_cheat_infinite_signatures",
      "wwe_cheat_max_health", "wwe_cheat_weak_enemy", "wwe_cheat_no_reversal"]),
]
# Only the game can list these: this PC's GPUs, and online play with the name typed in game (F4).
LEFT_OUT = {"vulkan_device", "wwe_online", "wwe_online_name", "wwe_online_server", "wwe_online_upnp"}

# The page wants one short sentence; the launcher's own help has room for more.
HELP = {
    "fullscreen": "Fill the screen, or play in a window.",
    "present_allow_overscan_cutoff": "Fills a 16:10 screen, like the Steam Deck's, by cropping a little of each side.",
    "user_language": "The language of the menus and text.",
    "present_vsync": "Stops the picture tearing. Off has the lowest input lag.",
    "vblank_follows_display": "Times the game to a 60, 120 or 240 Hz display, so no frame is held or dropped.",
    "graphics_preset": "High suits most graphics cards. Low suits the Steam Deck and laptops, Ultra a strong card.",
    "wwe_120fps_matches": "Offline matches at 120 fps, on a 120 Hz or faster display with a strong graphics card.",
    "wwe_native_renderer": "Native is fast and sharp. Switch to Emulated only if the picture is wrong or the game won't start.",
    "wwe_native_resolution_scale": "What the game draws at. 720p is the Xbox 360's own; higher is sharper and needs more power.",
    "wwe_native_cas": "Sharpens the final picture.",
    "wwe_native_anisotropy": "Keeps the mat, ropes and crowd sharp at an angle.",
    "wwe_native_color_mode": "Original has the Xbox 360's rich colours. Natural shows more detail in dark areas.",
    "wwe_60fps_entrances": "Entrances at 60 fps instead of the Xbox 360's 30.",
    "wwe_vibration_mode": "Enhanced rumbles on every hit you take. Original only on aerial hits, as on the Xbox 360.",
    "wwe_vibration_strength": "How strong every rumble is.",
    "mnk_mode": "Lets the keyboard play as player 1, alongside any controller.",
    "wwe_unlock_everything": "Opens every wrestler, arena, attire and match. Turn it off to see only what you unlocked yourself.",
    "wwe_skip_startup_logos": "Skips the logo movies, so the menu comes about 12 seconds sooner.",
    "wwe_short_loading_screens": "Cuts about 10 seconds of waiting before a match. The tips pass too fast to read.",
    "audio_mute": "Silences the game.",
    "wwe_cheat_infinite_finishers": "Your finisher bar is always full. Does nothing online.",
    "wwe_cheat_infinite_signatures": "Your signature bar is always full. Does nothing online.",
    "wwe_cheat_max_health": "You and your partner take no damage, but can still be pinned. Does nothing online.",
    "wwe_cheat_weak_enemy": "CPU opponents lose health three times as fast. Does nothing online.",
    "wwe_cheat_no_reversal": "CPU opponents can't reverse your moves. Does nothing online.",
}

# RecompLauncher's name for a key, to the game's (.tools/rexglue-source/src/ui/keybinds.cpp).
KEY_NAMES = {
    "Ctrl": "Control", "Page Up": "PageUp", "Page Down": "PageDown", "Backquote": "Backtick", "Equal": "Plus",
    "BracketLeft": "LBracket", "BracketRight": "RBracket", "Mouse Left": "LMB", "Mouse Right": "RMB",
    "Mouse Middle": "MMB", **{f"Numpad {n}": f"Numpad{n}" for n in range(10)}, "NumpadAdd": "NumpadPlus",
    "NumpadSubtract": "NumpadMinus", "NumpadMultiply": "NumpadStar", "NumpadDivide": "NumpadSlash",
}


def choice_label(choice):
    return choice["label"].replace(" %", "%")


def title_case(label):
    # The launcher's other rows are written this way.
    return re.sub(r"\b(?!fps\b|to\b)[a-z]", lambda first: first.group().upper(), label)


def row(setting, group, advanced, by_key):
    key = setting["key"]
    if "presets" in setting:
        members = setting["members"]
        choices = [{"label": p["label"], "set": dict(zip(members, p["values"]))} for p in setting["presets"]]
        defaults = {member: by_key[member]["default"] for member in members}
    else:
        choices = [{"label": choice_label(c), "set": {key: c["value"]}} for c in setting["choices"]]
        defaults = {key: setting["default"]}
    out = {"id": key, "label": title_case(setting["label"]), "help": HELP[key], "group": group, "choices": choices,
           "defaults": defaults}
    if advanced:
        out["advanced"] = True
    if setting["native_only"]:
        out["when"] = {"wwe_native_renderer": "true"}
    return out


def key_bindings():
    """The keyboard's keys, from the launcher's own list."""
    inputs = re.findall(r'new\("(keybind_\w+)", "([^"]+)", "([^"]+)"\)', KEY_BINDS.read_text(encoding="utf-8"))
    return {
        "id": "keys", "label": "Keyboard Keys", "group": "Controls", "advanced": True,
        "help": "The key for each controller button. X and A are quick strike and grab, Y and B strong ones.",
        "when": {"mnk_mode": "true"},
        "bindings": {"separator": ",", "max": 3, "names": KEY_NAMES,
                     "actions": [{"label": title_case(label), "key": key} for key, label, _ in inputs]},
        "defaults": {key: value for key, _, value in inputs},
    }


def settings(schema):
    by_key = {s["key"]: s for s in schema["settings"]}
    placed = {key for _, often, rest in PAGE for key in often + rest}
    if missing := set(by_key) - placed - LEFT_OUT:
        sys.exit(f"New settings: put {', '.join(sorted(missing))} in PAGE or LEFT_OUT")
    rows = []
    for group, often, rest in PAGE:
        rows += [row(by_key[key], group, key in rest, by_key) for key in often + rest]
        if group == "Controls":
            rows.append(key_bindings())
    return rows


# R-Truth was a free download of his own, out the same day as All-Time Greats. That their package
# holds him is inferred, as Pack 1 holds the free Honky Tonk Man; no real package was checked.
DLC = [
    ("dlc1", "Million Dollar Pack (Pack 1)",
     "Million Dollar Man, Ted DiBiase, Dusty Rhodes, Cody Rhodes and Honky Tonk Man."),
    ("dlc2", "All-Time Greats Pack", "Hawk, Animal, Jerry Lawler, Chris Jericho and R-Truth."),
    ("dlc3", "Southern Charisma Pack", "Big Boss Man, Michael Hayes and Mark Henry."),
]


def dlc(id, label, wrestlers):
    return {"id": id, "role": "dlc", "optional": True, "label": label,
            "help": f"{wrestlers} If you bought it: its package file from your console, or a zip.",
            "formats": [{"type": "file"}]}


def manifest(schema):
    launcher = ["WWEAllStarsLauncher.exe"]
    return {
        "$schema": "https://recomplauncher.com/schema/recomplauncher.json",
        "format": 1,
        "name": "WWE All Stars Recomp",
        "repo": "shaneomac1337/WWE-AllStars-Recomp",
        "inputs": [
            {
                "id": "game",
                "role": "game",
                "label": "WWE All Stars, USA/Europe disc (.iso)",
                "help": "The Xbox 360 USA/Europe release, dumped from your own disc.",
                "formats": [{"type": "file", "extensions": ["iso"]}],
                "check": {"ids": ["54510866"]},
            },
            {
                "id": "update",
                "role": "update",
                "label": "Title Update 2",
                "help": "The update from your own console: tu00000005_00000000, or a file starting with TU_. "
                        "A zip with it works too.",
                "formats": [{"type": "file"}],
            },
            *(dlc(*pack) for pack in DLC),
        ],
        "prepare": {
            "program": launcher,
            # The flag and its file are one argument: a file that isn't given leaves the whole of it out.
            "args": ["--setup", "--iso={input:game}", "--title-update={input:update}",
                     "--add-dlc={input:dlc1}", "--add-dlc2={input:dlc2}", "--add-dlc3={input:dlc3}"],
            "label": "Copying your game and preparing its graphics",
            "done": ["{data}/gamedata/.wweallstars-setup", "{data}/updatedata/.wweallstars-update"],
            "keeps_copy": True,
        },
        "start": {"program": launcher, "args": ["--play"], "opens": "game"},
        "config": [{"id": "main", "format": "toml", 
                    "file": [{"path": "{data}/userdata/wweallstars.settings.toml"}]}],
        "settings": settings(schema),
        # B13EBABEBABEBABE is the offline profile, the one the game saves under.
        "saves": [
            "{data}/userdata/B13EBABEBABEBABE",
            "{data}/userdata/achievements",
            "{data}/userdata/wweallstars.settings.toml",
        ],
        "folders": {"game": [{"path": "{data}/gamedata"}], "logs": [{"path": "{data}/logs"}],
                    "mods": [{"path": "{data}/mods"}]},
        "actions": [
            {"id": "mods", "label": "Open Mods Folder", "open": "mods",
             "help": "Put a mod here, as a folder, zip, 7z or rar. It is on the next time you play."},
            {"id": "logs", "label": "Open Logs Folder", "open": "logs"},
        ],
        "exit_codes": {
            "20": "The game files are missing or incomplete. Set the game up again from its page.",
            "21": "The game is already running. Close it first, then press Play.",
            "22": "Your graphics card stopped working in the Native renderer. Update its driver, or set Renderer to "
                  "Emulated in the game's settings and play again.",
        },
        "system": {
            "windows": {"version": "10", "graphics": {"vulkan": "1.3"}},
            "minimum": {
                "os": "Windows 10 or 11, 64-bit",
                "cpu": "64-bit, with SSE4.2 (nearly every PC since 2011)",
                "gpu": "A graphics card with Vulkan 1.3 and an up-to-date driver",
                "storage": "8 GB",
            },
            "notes": "A controller is recommended; the keyboard works too. Tested on Windows 11 with an AMD Radeon RX 7900 XT, and on the Steam Deck through Proton "
                     "(60 fps on the Low preset).",
        },
    }


def text():
    schema = json.loads(SCHEMA.read_text(encoding="utf-8"))
    return json.dumps(manifest(schema), indent=2, ensure_ascii=False) + "\n"


def main():
    if "--check" in sys.argv[1:]:
        current = OUTPUT.read_text(encoding="utf-8") if OUTPUT.exists() else ""
        if current != text():
            sys.exit("recomplauncher.json is out of date: run python scripts/recomplauncher_json.py")
        return
    OUTPUT.write_text(text(), encoding="utf-8", newline="\n")
    print(f"Wrote {OUTPUT}")


if __name__ == "__main__":
    main()
