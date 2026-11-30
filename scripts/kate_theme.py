"""Validate the Kate color theme before install.sh copies it.

KSyntaxHighlighting registers even a truncated theme by its name. If that
theme is selected, KTextEditor uses it instead of falling back to another
one, and text can turn solid black (AUDIT.md #376).

Python reads some files that Qt can't: NaN, numbers too big for a double,
very deep nesting (#377). So every value has to be one a theme uses (colors,
flags, short texts and one small number), and unknown fields are refused.

usage: kate_theme.py validate THEME-FILE"""
# SPDX-License-Identifier: BSD-2-Clause
import json
from pathlib import Path
import re
import sys

NAME = "Platinum Lavender"
SECTIONS = {"metadata", "text-styles", "custom-styles", "editor-colors"}
METADATA = {"copyright", "license", "name", "revision"}
MAX_REVISION = 2**31 - 1  # KDE reads it as an int, and as 0 if it doesn't fit
TEXT_STYLES = set("""Normal Keyword Function Variable ControlFlow Operator BuiltIn Extension
    Preprocessor Attribute Char SpecialChar String VerbatimString SpecialString Import DataType
    DecVal BaseN Float Constant Comment Documentation Annotation CommentVar RegionMarker
    Information Warning Alert Error Others""".split())
EDITOR_COLORS = set("""BackgroundColor TextSelection CurrentLine SearchHighlight ReplaceHighlight
    BracketMatching CodeFolding IconBorder LineNumbers CurrentLineNumber Separator
    IndentationLine TabMarker WordWrapMarker SpellChecking ModifiedLines SavedLines MarkBookmark
    MarkBreakpointActive MarkBreakpointReached MarkBreakpointDisabled MarkExecution MarkWarning
    MarkError TemplateBackground TemplatePlaceholder TemplateFocusedPlaceholder
    TemplateReadOnlyPlaceholder""".split())
STYLE_COLORS = {"text-color", "selected-text-color", "background-color", "selected-background-color"}
STYLE_FLAGS = {"bold", "italic", "underline", "strike-through"}


def unique(pairs: list) -> dict:
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("the same key is used twice")
    return result


def refuse_number(text: str) -> None:
    raise ValueError(f"{text[:20]} isn't a number a theme can use")


def decode(text: str) -> object:
    return json.loads(text, object_pairs_hook=unique, parse_constant=refuse_number, parse_float=refuse_number)


def kde_metadata(text: str) -> object:
    """The metadata the way KSyntaxHighlighting 6.32 finds it (themedata.cpp,
    ThemeData::load): from the first "metadata" in the text to the next }."""
    key = text.find('"metadata"')
    start, end = text.find("{", key), text.find("}", key)
    if key < 0 or start < 0 or end < start:
        raise ValueError("KDE can't find the metadata")
    try:
        return decode(text[start:end + 1])
    except ValueError as error:
        raise ValueError(f"KDE can't read the metadata: {error}") from error


def table(value: object, where: str) -> dict:
    if not isinstance(value, dict) or not value:
        raise ValueError(f"{where} is missing or empty")
    return value


def color(value: object, where: str) -> None:
    if not isinstance(value, str) or not re.fullmatch(r"#[0-9a-fA-F]{6}", value):
        raise ValueError(f"{where} isn't a #rrggbb color")


def exact(value: dict, names: set, where: str) -> None:
    if missing := sorted(names - value.keys()):
        raise ValueError(f"{where} is missing {', '.join(missing)}")
    if unknown := sorted(value.keys() - names):
        raise ValueError(f"{where} has unknown entries: {', '.join(unknown)}")


def style(value: object, where: str) -> None:
    for key, entry in table(value, where).items():
        if key in STYLE_COLORS:
            color(entry, f"{where} {key}")
        elif key not in STYLE_FLAGS or not isinstance(entry, bool):
            raise ValueError(f"{where} has an invalid {key}")


def validate(path: Path) -> None:
    text = path.read_bytes().decode("utf-8")
    theme = table(decode(text), "the theme")
    exact(theme, SECTIONS, "the theme")
    metadata = table(theme["metadata"], "metadata")
    exact(metadata, METADATA, "metadata")
    if metadata["name"] != NAME:
        raise ValueError(f"the theme isn't named {NAME}")
    if type(metadata["revision"]) is not int or not 1 <= metadata["revision"] <= MAX_REVISION:
        raise ValueError("metadata has no valid revision")
    if not isinstance(metadata["license"], str):
        raise ValueError("the license isn't a text")
    if not isinstance(metadata["copyright"], list) or not all(isinstance(line, str) for line in metadata["copyright"]):
        raise ValueError("the copyright isn't a list of texts")
    if kde_metadata(text) != metadata:
        raise ValueError("KDE would read other metadata")
    styles = table(theme.get("text-styles"), "text-styles")
    exact(styles, TEXT_STYLES, "text-styles")
    for name, entry in styles.items():
        style(entry, name)
        for key in ("text-color", "selected-text-color"):
            color(entry.get(key), f"{name} {key}")
    colors = table(theme.get("editor-colors"), "editor-colors")
    exact(colors, EDITOR_COLORS, "editor-colors")
    for name, entry in colors.items():
        color(entry, name)
    for language, entries in table(theme.get("custom-styles"), "custom-styles").items():
        for name, entry in table(entries, language).items():
            style(entry, f"{language}: {name}")


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] != "validate":
        sys.exit(__doc__)
    try:
        validate(Path(sys.argv[2]))
    except (OSError, ValueError, RecursionError) as error:
        sys.exit(f"{sys.argv[2]}: {error}")
