#pragma once
#include "FXStudioTheme.h"

namespace fxstudio
{
class LibraryView : public juce::Component
{
public:
    LibraryView()
    {
        searchBox.setTextToShowWhenEmpty("Buscar cancion, artista, BPM, tono...", juce::Colour(0xff8a9bb3));
        searchBox.onTextChange = [this] { applyFilter(); };
        addAndMakeVisible(searchBox);

        addAndMakeVisible(addFolderBtn);
        addFolderBtn.onClick = [this] { chooseFolder(); };

        addAndMakeVisible(analyzeBtn);
        addAndMakeVisible(stemsBtn);

        loadDemoEntries();
        scanFolder(juce::File::getSpecialLocation(juce::File::userMusicDirectory));
        applyFilter();
    }

    std::function<void(int deckIdx, const juce::File& file, float bpm)> onLoadToDeck;

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds();
        auto tr = b.removeFromTop(38).toFloat();
        g.setColour(juce::Colour(0xff0c121b));
        g.fillRoundedRectangle(tr, 8.0f);

        g.setColour(juce::Colour(0xff8a9bb3));
        g.setFont(juce::FontOptions(10.5f));
        g.drawText(juce::String(filteredIndices.size()) + " canciones",
                   tr.reduced(12, 0), juce::Justification::centredRight);

        b.removeFromTop(8);
        auto left = b.removeFromLeft(200).toFloat();
        g.setColour(juce::Colour(0xff0c121b));
        g.fillRoundedRectangle(left, 8.0f);

        g.setColour(juce::Colour(0xff8a9bb3));
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawText("CARPETAS", left.reduced(10, 8).removeFromTop(18), juce::Justification::centredLeft);

        static const char* folders[7] = {
            "Toda la musica", "Favoritos", "Set de esta noche",
            "Samples", "Mis creaciones", "~/Musica/Reggaeton", "~/Musica/House"
        };
        for (int i = 0; i < 7; ++i)
        {
            auto r = juce::Rectangle<float>(left.getX() + 8, left.getY() + 34 + i * 28, left.getWidth() - 16, 24);
            if (i == 0)
            {
                g.setColour(juce::Colour(0xff121b28));
                g.fillRoundedRectangle(r, 5.0f);
                g.setColour(juce::Colour(0xff00e5ff));
            }
            else
            {
                g.setColour(juce::Colour(0xffeef4fc));
            }
            g.setFont(juce::FontOptions(11.0f));
            g.drawText(folders[i], r.reduced(8, 0), juce::Justification::centredLeft);
        }

        b.removeFromLeft(8);
        auto table = b.toFloat();
        g.setColour(juce::Colour(0xff0c121b));
        g.fillRoundedRectangle(table, 8.0f);

        auto hdr = table.removeFromTop(28);
        g.setColour(juce::Colour(0xff8a9bb3));
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawText("Titulo",   static_cast<int>(hdr.getX() + 12),  static_cast<int>(hdr.getY()), 220, 28, juce::Justification::centredLeft);
        g.drawText("Artista",  static_cast<int>(hdr.getX() + 240), static_cast<int>(hdr.getY()), 150, 28, juce::Justification::centredLeft);
        g.drawText("BPM",      static_cast<int>(hdr.getX() + 400), static_cast<int>(hdr.getY()), 60,  28, juce::Justification::centredLeft);
        g.drawText("Tono",     static_cast<int>(hdr.getX() + 470), static_cast<int>(hdr.getY()), 60,  28, juce::Justification::centredLeft);
        g.drawText("Duracion", static_cast<int>(hdr.getX() + 540), static_cast<int>(hdr.getY()), 70,  28, juce::Justification::centredLeft);
        g.drawText("Stems",    static_cast<int>(hdr.getX() + 620), static_cast<int>(hdr.getY()), 80,  28, juce::Justification::centredLeft);
        g.drawText("Cargar",   static_cast<int>(hdr.getRight() - 120), static_cast<int>(hdr.getY()), 100, 28, juce::Justification::centredLeft);

        int maxRows = juce::jmin(static_cast<int>(filteredIndices.size()), 18);
        for (int row = 0; row < maxRows; ++row)
        {
            const auto& e = entries[static_cast<size_t>(filteredIndices[static_cast<size_t>(row)])];
            float y = table.getY() + row * 32.0f;
            g.setColour(juce::Colour(0xff18222f));
            g.drawLine(table.getX(), y + 31.0f, table.getRight(), y + 31.0f);

            g.setColour(juce::Colour(0xffeef4fc));
            g.setFont(juce::FontOptions(11.0f));
            g.drawText(e.title, static_cast<int>(table.getX() + 12), static_cast<int>(y), 220, 32, juce::Justification::centredLeft, true);
            g.setColour(juce::Colour(0xff8a9bb3));
            g.drawText(e.artist, static_cast<int>(table.getX() + 240), static_cast<int>(y), 150, 32, juce::Justification::centredLeft, true);
            g.setColour(juce::Colour(0xffeef4fc));
            g.drawText(juce::String(e.bpm, 0), static_cast<int>(table.getX() + 400), static_cast<int>(y), 60, 32, juce::Justification::centredLeft);
            g.drawText(e.key, static_cast<int>(table.getX() + 470), static_cast<int>(y), 60, 32, juce::Justification::centredLeft);
            g.setColour(juce::Colour(0xff8a9bb3));
            g.drawText(e.dur, static_cast<int>(table.getX() + 540), static_cast<int>(y), 70, 32, juce::Justification::centredLeft);
            g.setColour(e.stems ? juce::Colour(0xff3ddc84) : juce::Colour(0xff8a9bb3));
            g.drawText(e.stems ? "listos" : "--", static_cast<int>(table.getX() + 620), static_cast<int>(y), 80, 32, juce::Justification::centredLeft);
        }
    }

    void resized() override
    {
        auto b = getLocalBounds();
        auto tr = b.removeFromTop(38).reduced(8, 6);
        searchBox.setBounds(tr.removeFromLeft(260));
        tr.removeFromLeft(8);
        addFolderBtn.setBounds(tr.removeFromLeft(110).reduced(2, 0));
        analyzeBtn.setBounds(tr.removeFromLeft(130).reduced(2, 0));
        stemsBtn.setBounds(tr.removeFromLeft(110).reduced(2, 0));

        layoutRowButtons();
    }

private:
    struct Entry { juce::String title, artist; float bpm; juce::String key, dur; bool stems; juce::File file; };

    void loadDemoEntries()
    {
        struct Song { const char* title; const char* artist; float bpm; const char* key; const char* dur; bool stems; };
        static const Song songs[10] = {
            { "Noche de Fuego",   "DJ Ardesy",   128.0f, "8A",  "3:42", true },
            { "Perreo Galactico", "Luna Beats",   96.0f, "5A",  "3:15", true },
            { "Deep Horizon",     "Kaleo",       124.0f, "11B", "6:20", false },
            { "Calle 61",         "Ardesy61",    100.0f, "2A",  "2:58", true },
            { "Afro Sunrise",     "Mavu",        122.0f, "9A",  "5:47", false },
            { "Bass Theory",      "Nox",         140.0f, "4A",  "4:05", true },
            { "Tech Ritual",      "Orbe",        126.0f, "7A",  "6:02", false },
            { "Cumbia Neon",      "Sonido Sur",  105.0f, "10B", "3:33", true },
            { "Mi creacion #1",   "Tu",          120.0f, "5A",  "1:20", false },
            { "Golden Hour",      "Selva",       118.0f, "12B", "4:44", true }
        };
        for (const auto& s : songs)
            entries.push_back({ s.title, s.artist, s.bpm, s.key, s.dur, s.stems, juce::File() });
    }

    void scanFolder(const juce::File& folder)
    {
        if (!folder.isDirectory()) return;
        for (const auto& f : folder.findChildFiles(juce::File::findFiles, true, "*.wav;*.mp3;*.flac;*.ogg;*.aiff"))
        {
            entries.push_back({ f.getFileNameWithoutExtension(), folder.getFileName(), 126.0f, "8A", "--:--", false, f });
            if (entries.size() >= 60) break;
        }
    }

    void chooseFolder()
    {
        chooser = std::make_unique<juce::FileChooser>("Elegir carpeta de musica",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory));
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
            [this](const juce::FileChooser& fc)
            {
                auto dir = fc.getResult();
                if (dir.isDirectory())
                {
                    scanFolder(dir);
                    applyFilter();
                }
            });
    }

    void applyFilter()
    {
        filteredIndices.clear();
        auto q = searchBox.getText().trim().toLowerCase();
        for (int i = 0; i < static_cast<int>(entries.size()); ++i)
        {
            const auto& e = entries[static_cast<size_t>(i)];
            if (q.isEmpty() || e.title.toLowerCase().contains(q) || e.artist.toLowerCase().contains(q)
                || juce::String(e.bpm, 0).contains(q) || e.key.toLowerCase().contains(q))
                filteredIndices.push_back(i);
        }

        loadBtns.clear();
        auto theme = ThemeColors::neon();
        int maxRows = juce::jmin(static_cast<int>(filteredIndices.size()), 18);
        for (int row = 0; row < maxRows; ++row)
        {
            const auto& e = entries[static_cast<size_t>(filteredIndices[static_cast<size_t>(row)])];
            for (int d = 0; d < 4; ++d)
            {
                auto* b = loadBtns.add(new juce::TextButton(juce::String(d + 1)));
                b->getProperties().set("solidBtn", true);
                b->getProperties().set("smallFont", true);
                b->setColour(juce::TextButton::buttonOnColourId, theme.decks[static_cast<size_t>(d)]);
                b->onClick = [this, d, file = e.file, bpm = e.bpm]
                {
                    if (onLoadToDeck) onLoadToDeck(d, file, bpm);
                };
                addAndMakeVisible(b);
            }
        }
        layoutRowButtons();
        repaint();
    }

    void layoutRowButtons()
    {
        auto b = getLocalBounds();
        b.removeFromTop(38);
        b.removeFromTop(8);
        b.removeFromLeft(208);
        b.removeFromTop(28);
        int maxRows = loadBtns.size() / 4;
        for (int row = 0; row < maxRows; ++row)
        {
            int y = b.getY() + row * 32 + 5;
            int x = b.getRight() - 120;
            for (int d = 0; d < 4; ++d)
                loadBtns[row * 4 + d]->setBounds(x + d * 26, y, 22, 22);
        }
    }

    std::vector<Entry> entries;
    std::vector<int> filteredIndices;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextEditor searchBox;
    juce::TextButton addFolderBtn { "+ Anadir carpeta" }, analyzeBtn { "Analizar BPM / tono" }, stemsBtn { "Separar stems" };
    juce::OwnedArray<juce::TextButton> loadBtns;
};
} // namespace fxstudio
