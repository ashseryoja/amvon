#pragma once
#include "Styling.h"
#include <QTimer>

namespace amvon::editor {

class SlideEditor;

/// Where typed words stand: laid out by the same rules as the drawing of the slide, but with one place for every stored letter.
struct TypingLayout {
    TypingLayout(const ProElement &e, const RichText &t, const TextStyle &next);
    TextLayout layout;
    /// The object as it is drawn meanwhile: with its lines as they are typed.
    static ProElement open(const ProElement &e);
    /// Capitals the way the screen shows them, letter for letter, and room for list markers.
    static RichText prepared(const RichText &t, ProElement::Capitalization all);
};

/// The words of one object being typed in place: text, caret, selection, history. The canvas draws them; keys and clicks come from `TypingItem`.
class TypingSession : public QObject {
    Q_OBJECT
public:
    TypingSession(SlideEditor *editor, const ProElement &e, bool selectAll);
    const QString id;

    const RichText &text() const { return words; }
    /// With the letters an input method is still composing.
    RichText shown() const;
    int length() const { return words.length(); }
    int caret() const { return cursor; }
    int anchor() const { return fixed; }
    int selectionStart() const { return qMin(cursor, fixed); }
    int selectionLength() const { return qAbs(cursor - fixed); }
    bool hasSelection() const { return cursor != fixed; }
    /// Some of the letters are chosen, not all.
    bool isPart() const { const int n = selectionLength(); return n > 0 && n < length(); }
    void select(int anchor, int caret);
    void selectAll() { select(0, length()); }

    // Typing. Letters take the look of the ones before them, or the one chosen for them.
    /// Replaces the selection.
    void insert(const QString &t);
    void insert(const RichText &t);
    enum class Step { Letter, Word, Line, Paragraph, All };
    /// Moves the caret; `keep` stretches the selection.
    void move(Step by, bool forward, bool keep);
    /// To the letter that stands left or right of the caret on the screen, also in text written from right to left.
    void moveSideways(bool right, bool keep);
    void moveLine(int lines, bool keep);
    void erase(Step by, bool forward);
    int wordStart(int at) const;
    int wordEnd(int at) const;
    /// The word, or the paragraph, at a place.
    std::pair<int, int> wordAt(int at) const;
    std::pair<int, int> paragraphAt(int at) const;

    // Input methods
    void compose(const QString &preedit, int caretInside);
    const QString &composed() const { return preedit; }
    int caretShown() const { return cursor + (preedit.isEmpty() ? 0 : preeditCaret); }

    // Clipboard
    QMimeData *copied() const;
    /// Text from elsewhere takes the look of the place it is pasted into; `styled` keeps its own.
    bool paste(const QMimeData *m, bool styled = false);
    static bool canPaste(const QMimeData *m);

    // Style
    /// One style for each run under the selection; of the whole text when nothing is selected.
    QList<TextStyle> styles() const;
    void style(bool paragraphs, const Styling &change);
    const TextStyle &next() const { return typed; }

    // History
    bool canUndo() const { return !undone.isEmpty(); }
    bool canRedo() const { return !redone.isEmpty(); }
    void undo();
    void redo();

    /// Puts the words into the slide: after a pause, and when typing ends.
    void save();
    void discard() { pause.stop(); isOver = true; }
    /// True when the stored words changed behind this session's back, for example by undo.
    bool isStale(const ProElement &e) const;
    /// Counts what the host was told by others, so that a step back can take its own last step away again.
    void hostChanged() { ++news; }

    const TypingLayout &layout() const;
    /// The object as the slide has it now, for its place and size.
    ProElement element() const;
    /// Keys that mean something else where the words are typed, such as Tab. True when the key was used up.
    std::function<bool(int key, Qt::KeyboardModifiers)> onKey;
signals:
    /// The words or their looks changed.
    void changed();
    /// The caret or the selection moved.
    void moved();
private:
    struct State { RichText words; int cursor, fixed; TextStyle typed; };
    void put(int from, int length, const RichText &t);
    void remember(int kind);
    void touched();
    void lookHere();
    SlideEditor *editor;
    RichText words;
    int cursor = 0, fixed = 0;
    TextStyle typed;
    QString preedit;
    int preeditCaret = 0;
    QList<State> undone, redone;
    /// Letters typed one after the other are one step back.
    int run = 0;
    std::optional<double> column;
    QTimer pause;
    bool isOver = false, isSaving = false;
    /// What this session put into the slide, first the words it found there.
    struct Saved { RichText words; quint64 news; };
    QList<Saved> saved;
    quint64 news = 0;
    mutable std::optional<TypingLayout> placed;
    mutable ProElement placedFor;
};

} // namespace amvon::editor
