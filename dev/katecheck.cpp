// SPDX-License-Identifier: BSD-2-Clause
// Checks extras/kate/PlatinumLavender.theme against every format of every
// language the installed KSyntaxHighlighting knows. See check-kate.sh.
//
// usage: katecheck THEME-FILE    (the file itself must be in
//        XDG_DATA_HOME/org.kde.syntax-highlighting/themes)
#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Format>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/Theme>

#include <QColor>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace KSyntaxHighlighting;

static double luminance(const QColor &color)
{
    const auto linear = [](double x) {
        return x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
}

static double contrast(const QColor &a, const QColor &b)
{
    const auto [low, high] = std::minmax({luminance(a), luminance(b)});
    return (high + 0.05) / (low + 0.05);
}

static int failures = 0;

static void check(const char *what, int bad, int total)
{
    // Nothing to check is a failure too: distributions may keep the language
    // files in XDG_DATA_DIRS, and without them every check would pass.
    const bool failed = bad || !total;
    printf("%s %s (%d of %d)\n", failed ? "FAIL   " : "ok     ", what, total - bad, total);
    failures += failed ? 1 : 0;
}

// What KTextEditor 6.32 paints behind a marked line (katerenderer.cpp,
// paintTextLineBackground): 10% of the marks' average color. On the current
// line the average is divided by the number of marks a second time, so more
// marks make it darker. Every combination of marks is covered (AUDIT #373).
static QList<QColor> markedLines(const QColor &line, const QList<QColor> &marks, bool current)
{
    QList<QColor> result;
    for (int set = 1; set < 1 << marks.size(); ++set) {
        int red = 0, green = 0, blue = 0, count = 0;
        for (int i = 0; i < marks.size(); ++i) {
            if (set & 1 << i) {
                red += marks[i].red();
                green += marks[i].green();
                blue += marks[i].blue();
                ++count;
            }
        }
        for (int pass = 0; pass < (current ? 2 : 1); ++pass) {
            red /= count;
            green /= count;
            blue /= count;
        }
        result << QColor(int(line.red() * 0.9 + red * 0.1), int(line.green() * 0.9 + green * 0.1), int(line.blue() * 0.9 + blue * 0.1));
    }
    return result;
}

static QColor worstBackground(const QColor &text, const QList<QColor> &backgrounds)
{
    return *std::min_element(backgrounds.begin(), backgrounds.end(), [&text](const QColor &a, const QColor &b) {
        return contrast(text, a) < contrast(text, b);
    });
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QFile file(QString::fromLocal8Bit(argc > 1 ? argv[1] : ""));
    if (!file.open(QIODevice::ReadOnly)) {
        fprintf(stderr, "katecheck: can't read the theme file\n");
        return 2;
    }
    const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
    Repository repository;
    const Theme theme = repository.theme(json[QLatin1String("metadata")][QLatin1String("name")].toString());
    if (!theme.isValid()) {
        fprintf(stderr, "katecheck: KSyntaxHighlighting didn't load the theme\n");
        return 2;
    }
    // Another theme with the same name and a higher revision wins (AUDIT #374).
    const QString loaded = QFileInfo(theme.filePath()).canonicalFilePath();
    if (loaded.isEmpty() || loaded != QFileInfo(file.fileName()).canonicalFilePath()) {
        fprintf(stderr, "katecheck: KSyntaxHighlighting loaded %s instead of %s\n", qPrintable(theme.filePath()),
                qPrintable(file.fileName()));
        return 2;
    }
    const auto editor = [&theme](Theme::EditorColorRole role) {
        return QColor::fromRgba(theme.editorColor(role));
    };
    const QColor selection = editor(Theme::TextSelection);
    const QList<QColor> tints = {editor(Theme::BackgroundColor), editor(Theme::CurrentLine), editor(Theme::SearchHighlight),
                                 editor(Theme::ReplaceHighlight), editor(Theme::BracketMatching), editor(Theme::CodeFolding),
                                 editor(Theme::TemplateBackground), editor(Theme::TemplatePlaceholder),
                                 editor(Theme::TemplateFocusedPlaceholder), editor(Theme::TemplateReadOnlyPlaceholder)};

    const QList<QColor> marks = {editor(Theme::MarkBookmark), editor(Theme::MarkBreakpointActive), editor(Theme::MarkBreakpointReached),
                                 editor(Theme::MarkBreakpointDisabled), editor(Theme::MarkExecution), editor(Theme::MarkWarning),
                                 editor(Theme::MarkError)};
    const QList<QColor> marked = markedLines(editor(Theme::BackgroundColor), marks, false)
        + markedLines(editor(Theme::CurrentLine), marks, true);

    int formats = 0, plain = 0, lowNormal = 0, lowTint = 0, lowMarked = 0, lowSelected = 0, hidden = 0;
    QHash<QString, QSet<QString>> known;
    const auto definitions = repository.definitions();
    for (const Definition &definition : definitions) {
        const auto list = definition.formats();
        for (const Format &format : list) {
            ++formats;
            known[definition.name()].insert(format.name());
            const auto report = [&](const char *kind, const QColor &fg, const QColor &bg) {
                printf("        %s\t%s\t%s\t%s on %s\t%.2f:1\n", kind, qPrintable(definition.name()), qPrintable(format.name()),
                       qPrintable(fg.name()), qPrintable(bg.name()), contrast(fg, bg));
            };
            const QColor text = format.textColor(theme);
            const bool own = format.hasBackgroundColor(theme);
            const QColor background = own ? format.backgroundColor(theme) : tints.first();
            if (contrast(text, background) < 4.5) {
                ++lowNormal;
                report("normal", text, background);
            }
            if (!own) {
                // Kate paints these behind the text, which keeps its color.
                ++plain;
                if (const QColor worst = worstBackground(text, tints); contrast(text, worst) < 4.5) {
                    ++lowTint;
                    report("tint", text, worst);
                }
                if (const QColor worst = worstBackground(text, marked); contrast(text, worst) < 4.5) {
                    ++lowMarked;
                    report("marked", text, worst);
                }
            }
            // A format's own selection color replaces the editor's (AUDIT #370).
            QColor selectedText = format.selectedTextColor(theme);
            if (!selectedText.isValid() || !selectedText.alpha()) {
                selectedText = text;
            }
            QColor selected = format.selectedBackgroundColor(theme);
            if (!selected.isValid() || !selected.alpha()) {
                selected = selection;
            }
            if (contrast(selectedText, selected) < 4.5) {
                ++lowSelected;
                report("selected", selectedText, selected);
            }
            if (selected != selection) {
                ++hidden;
                report("fill", selectedText, selected);
            }
        }
    }
    check("normal text has 4.5:1 contrast", lowNormal, formats);
    check("text has 4.5:1 contrast on the current line, search and other tints", lowTint, plain);
    check("text has 4.5:1 contrast on marked lines, with and without the cursor", lowMarked, plain);
    check("selected text has 4.5:1 contrast", lowSelected, formats);
    check("selected text has the theme's selection fill", hidden, formats);

    int overrides = 0, dead = 0;
    const QJsonObject custom = json[QLatin1String("custom-styles")].toObject();
    for (auto language = custom.begin(); language != custom.end(); ++language) {
        const QJsonObject styles = language.value().toObject();
        for (auto style = styles.begin(); style != styles.end(); ++style) {
            ++overrides;
            if (!known.value(language.key()).contains(style.key())) {
                ++dead;
                printf("        unused\t%s\t%s\n", qPrintable(language.key()), qPrintable(style.key()));
            }
        }
    }
    check("every language override matches a real format", dead, overrides);
    return failures ? 1 : 0;
}
