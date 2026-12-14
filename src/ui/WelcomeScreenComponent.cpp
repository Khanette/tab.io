#include "WelcomeScreenComponent.h"
#include "../model/DrumMap.h"

namespace notate {

//==============================================================================
// ActionLinkButton ("New File (Ctrl+N)" / "Open File... (Ctrl+O)")
//==============================================================================
WelcomeScreenComponent::ActionLinkButton::ActionLinkButton(bool isOpenIcon)
    : juce::Button("ActionLink"), openFolderStyle(isOpenIcon) {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus(false);
}

void WelcomeScreenComponent::ActionLinkButton::setTexts(const juce::String& label, const juce::String& shortcut) {
    mainText = label;
    shortcutText = shortcut;
    repaint();
}

void WelcomeScreenComponent::ActionLinkButton::paintButton(juce::Graphics& g, bool isHovered, bool isDown) {
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    if (isDown) {
        g.setColour(theme::bgHover.withAlpha(0.75f));
        g.fillRoundedRectangle(b, 5.0f);
    } else if (isHovered) {
        g.setColour(theme::bgElevated.withAlpha(0.65f));
        g.fillRoundedRectangle(b, 5.0f);
    }

    auto iconArea = b.removeFromLeft(28.0f);
    float cx = iconArea.getCentreX();
    float cy = iconArea.getCentreY();
    g.setColour(isHovered ? juce::Colours::white : theme::textPrimary.withAlpha(0.9f));

    if (!openFolderStyle) {
        // Document page icon
        juce::Rectangle<float> doc(cx - 5.5f, cy - 7.0f, 11.0f, 14.0f);
        g.drawRoundedRectangle(doc, 1.5f, 1.4f);
        g.drawLine(doc.getRight() - 4.0f, doc.getY(), doc.getRight(), doc.getY() + 4.0f, 1.3f);
        g.drawLine(doc.getX() + 2.5f, cy + 0.5f, doc.getRight() - 2.5f, cy + 0.5f, 1.1f);
        g.drawLine(doc.getX() + 2.5f, cy + 3.5f, doc.getRight() - 3.5f, cy + 3.5f, 1.1f);
    } else {
        // Folder icon
        juce::Path folder;
        folder.startNewSubPath(cx - 7.0f, cy - 5.0f);
        folder.lineTo(cx - 2.0f, cy - 5.0f);
        folder.lineTo(cx - 0.5f, cy - 3.0f);
        folder.lineTo(cx + 7.0f, cy - 3.0f);
        folder.lineTo(cx + 7.0f, cy + 5.5f);
        folder.lineTo(cx - 7.0f, cy + 5.5f);
        folder.closeSubPath();
        g.fillPath(folder);
    }

    auto shortcutArea = b.removeFromRight(74.0f);
    g.setColour(isHovered ? juce::Colours::white : theme::textPrimary);
    g.setFont(juce::Font(14.5f, juce::Font::plain));
    g.drawText(mainText, b.toNearestInt(), juce::Justification::centredLeft, true);

    g.setColour(theme::textSecondary.withAlpha(0.75f));
    g.setFont(juce::Font(13.0f, juce::Font::plain));
    g.drawText(shortcutText, shortcutArea.toNearestInt(), juce::Justification::centredRight, true);
}

//==============================================================================
// CategoryTabButton (RECENT FILES | LOCAL FILES | TEMPLATES | IMPORT)
//==============================================================================
WelcomeScreenComponent::CategoryTabButton::CategoryTabButton()
    : juce::Button("CatTab") {
    setClickingTogglesState(true);
    setRadioGroupId(707);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus(false);
}

void WelcomeScreenComponent::CategoryTabButton::paintButton(juce::Graphics& g, bool isHovered, bool) {
    bool active = getToggleState();
    auto b = getLocalBounds().toFloat();

    g.setColour(active ? juce::Colours::white
                       : (isHovered ? theme::textPrimary : theme::textSecondary.withAlpha(0.85f)));
    g.setFont(juce::Font(14.0f, active ? juce::Font::bold : juce::Font::plain));
    g.drawText(getButtonText(), b.toNearestInt(), juce::Justification::centred);

    if (active) {
        float ulW = std::min(b.getWidth() - 16.0f, 118.0f);
        g.setColour(theme::accentBlue);
        g.fillRoundedRectangle(b.getCentreX() - ulW * 0.5f, b.getBottom() - 2.5f, ulW, 2.5f, 1.2f);
    }
}

//==============================================================================
// PreviewOpenButton (Corner Expand Arrow / Center Play-Open Pill)
//==============================================================================
WelcomeScreenComponent::PreviewOpenButton::PreviewOpenButton(Style s)
    : juce::Button("PreviewOpen"), style(s) {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus(false);
}

void WelcomeScreenComponent::PreviewOpenButton::paintButton(juce::Graphics& g, bool isHovered, bool isDown) {
    auto b = getLocalBounds().toFloat().reduced(0.5f);
    if (style == Style::CornerExpand) {
        g.setColour(isDown ? theme::accentBlue : (isHovered ? theme::bgHover : theme::bgElevated));
        g.fillRoundedRectangle(b, 4.5f);
        g.setColour(theme::borderSubtle);
        g.drawRoundedRectangle(b, 4.5f, 1.0f);

        float cx = b.getCentreX();
        float cy = b.getCentreY();
        g.setColour(juce::Colours::white);
        // Open-in-editor square + diagonal arrow icon
        g.drawRoundedRectangle(cx - 5.5f, cy - 4.0f, 9.0f, 9.5f, 1.2f, 1.3f);
        g.drawLine(cx - 0.5f, cy + 0.5f, cx + 5.5f, cy - 5.5f, 1.6f);
        g.drawLine(cx + 1.5f, cy - 5.5f, cx + 5.5f, cy - 5.5f, 1.6f);
        g.drawLine(cx + 5.5f, cy - 5.5f, cx + 5.5f, cy - 1.5f, 1.6f);
    } else {
        auto baseCol = isDown ? theme::accentBlue : (isHovered ? theme::accentBlue.withAlpha(0.95f) : juce::Colour(0xff5b6478).withAlpha(0.90f));
        g.setColour(baseCol);
        g.fillRoundedRectangle(b, 6.0f);
        g.setColour(juce::Colours::white.withAlpha(isHovered ? 0.55f : 0.25f));
        g.drawRoundedRectangle(b, 6.0f, 1.1f);

        float cx = b.getCentreX();
        float cy = b.getCentreY();
        g.setColour(juce::Colours::white);
        juce::Path tri;
        tri.addTriangle(cx - 5.0f, cy - 7.0f, cx - 5.0f, cy + 7.0f, cx + 7.5f, cy);
        g.fillPath(tri);
    }
}

//==============================================================================
// WelcomeScreenComponent
//==============================================================================
WelcomeScreenComponent::WelcomeScreenComponent() {
    setOpaque(true);

    newFileBtn.onClick = [this]() {
        if (onNewBlankFile) onNewBlankFile();
    };
    openFileBtn.onClick = [this]() {
        if (onOpenFileDialog) onOpenFileDialog();
    };
    addAndMakeVisible(newFileBtn);
    addAndMakeVisible(openFileBtn);

    searchBox.setFont(juce::Font(14.0f));
    searchBox.setColour(juce::TextEditor::backgroundColourId, theme::bgDarkest);
    searchBox.setColour(juce::TextEditor::outlineColourId, theme::accentBlue.withAlpha(0.75f));
    searchBox.setColour(juce::TextEditor::focusedOutlineColourId, theme::accentBlue);
    searchBox.setIndents(28, 5);
    searchBox.onTextChange = [this]() { rebuildVisibleItems(); };
    addAndMakeVisible(searchBox);

    auto wireTab = [&](CategoryTabButton& btn, TabCategory cat) {
        btn.onClick = [this, cat]() { setActiveTab(cat); };
        addAndMakeVisible(btn);
    };
    wireTab(recentTabBtn,    TabCategory::RecentFiles);
    wireTab(localTabBtn,     TabCategory::LocalFiles);
    wireTab(templatesTabBtn, TabCategory::Templates);
    wireTab(importTabBtn,    TabCategory::Import);
    recentTabBtn.setToggleState(true, juce::dontSendNotification);

    fileListBox.setModel(this);
    fileListBox.setRowHeight(34);
    fileListBox.setColour(juce::ListBox::backgroundColourId, juce::Colour(0xff15171d));
    fileListBox.setColour(juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(fileListBox);

    clearRecentBtn.setWantsKeyboardFocus(false);
    clearRecentBtn.setColour(juce::TextButton::buttonColourId, theme::bgElevated);
    clearRecentBtn.onClick = [this]() {
        AppSettings::instance().clearRecentFiles();
        if (onRecentFilesCleared) onRecentFilesCleared();
        refreshLists();
    };
    addAndMakeVisible(clearRecentBtn);

    cornerOpenBtn.onClick = [this]() { openSelectedRow(fileListBox.getSelectedRow()); };
    centerPlayBtn.onClick = [this]() { openSelectedRow(fileListBox.getSelectedRow()); };
    addAndMakeVisible(cornerOpenBtn);
    addAndMakeVisible(centerPlayBtn);

    prevTrackBtn.setWantsKeyboardFocus(false);
    prevTrackBtn.onClick = [this]() {
        if (previewSong && !previewSong->tracks.empty() && previewTrackIndex > 0) {
            previewTrackIndex--;
            previewTrackCombo.setSelectedId(previewTrackIndex + 1, juce::dontSendNotification);
            repaint();
        }
    };
    nextTrackBtn.setWantsKeyboardFocus(false);
    nextTrackBtn.onClick = [this]() {
        if (previewSong && previewTrackIndex + 1 < static_cast<int>(previewSong->tracks.size())) {
            previewTrackIndex++;
            previewTrackCombo.setSelectedId(previewTrackIndex + 1, juce::dontSendNotification);
            repaint();
        }
    };
    previewTrackCombo.setWantsKeyboardFocus(false);
    previewTrackCombo.onChange = [this]() {
        int id = previewTrackCombo.getSelectedId();
        if (previewSong && id >= 1 && id <= static_cast<int>(previewSong->tracks.size())) {
            previewTrackIndex = id - 1;
            repaint();
        }
    };
    addAndMakeVisible(prevTrackBtn);
    addAndMakeVisible(previewTrackCombo);
    addAndMakeVisible(nextTrackBtn);

    applyLanguage();
    refreshLists();
}

void WelcomeScreenComponent::applyLanguage() {
    newFileBtn.setTexts(i18n::tr("New File", "Yeni Dosya"), "(Ctrl+N)");
    openFileBtn.setTexts(i18n::tr("Open File...", "Dosya Aç..."), "(Ctrl+O)");
    searchBox.setTextToShowWhenEmpty(i18n::tr("Search...", "Ara..."), theme::textSecondary.withAlpha(0.7f));

    recentTabBtn.setButtonText(i18n::tr("RECENT FILES", "SON DOSYALAR"));
    localTabBtn.setButtonText(i18n::tr("LOCAL FILES", "YEREL DOSYALAR"));
    templatesTabBtn.setButtonText(i18n::tr("TEMPLATES", "ŞABLONLAR"));
    importTabBtn.setButtonText(i18n::tr("IMPORT", "İÇE AKTAR"));

    clearRecentBtn.setButtonText(i18n::tr("Clear Recent Files", "Son Dosyaları Temizle"));
    cornerOpenBtn.setTooltip(i18n::tr("Open Selected in Editor", "Seçili Dosyayı Editörde Aç"));
    centerPlayBtn.setTooltip(i18n::tr("Open in Editor", "Editörde Aç"));

    refreshLists();
}

void WelcomeScreenComponent::setActiveTab(TabCategory cat) {
    activeTab = cat;
    recentTabBtn.setToggleState(cat == TabCategory::RecentFiles, juce::dontSendNotification);
    localTabBtn.setToggleState(cat == TabCategory::LocalFiles, juce::dontSendNotification);
    templatesTabBtn.setToggleState(cat == TabCategory::Templates, juce::dontSendNotification);
    importTabBtn.setToggleState(cat == TabCategory::Import, juce::dontSendNotification);
    refreshLists();
}

void WelcomeScreenComponent::refreshLists() {
    allItems.clear();

    if (activeTab == TabCategory::RecentFiles) {
        const auto& recents = AppSettings::instance().getRecentFiles();
        for (const auto& p : recents) {
            juce::File f(p);
            if (!f.existsAsFile()) continue;
            auto ext = f.getFileExtension().toLowerCase();
            juce::String badge = (ext == ".tabio" || ext == ".notate") ? "TAB"
                               : (ext.startsWith(".gp") ? "GP"
                               : ((ext == ".mid" || ext == ".midi") ? "MID" : "FILE"));
            allItems.push_back({ f.getFileNameWithoutExtension(), f.getParentDirectory().getFullPathName(), badge, f, -1, -1 });
        }
    } else if (activeTab == TabCategory::LocalFiles) {
        juce::Array<juce::File> searchDirs;
        auto docs = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
        if (docs.isDirectory()) searchDirs.add(docs);
        auto desktop = juce::File::getSpecialLocation(juce::File::userDesktopDirectory);
        if (desktop.isDirectory()) searchDirs.add(desktop);

        for (const auto& p : AppSettings::instance().getRecentFiles()) {
            auto parent = juce::File(p).getParentDirectory();
            if (parent.isDirectory() && !searchDirs.contains(parent))
                searchDirs.add(parent);
        }

        juce::StringArray seenPaths;
        for (const auto& dir : searchDirs) {
            auto found = dir.findChildFiles(juce::File::findFiles, false, "*.tabio;*.notate;*.gp3;*.gp4;*.gp5;*.gp;*.gpx;*.mid;*.midi");
            for (const auto& f : found) {
                auto full = f.getFullPathName();
                if (seenPaths.contains(full, true)) continue;
                seenPaths.add(full);
                auto ext = f.getFileExtension().toLowerCase();
                juce::String badge = (ext == ".tabio" || ext == ".notate") ? "TAB"
                                   : (ext.startsWith(".gp") ? "GP" : "MID");
                allItems.push_back({ f.getFileNameWithoutExtension(), f.getParentDirectory().getFileName(), badge, f, -1, -1 });
                if (allItems.size() >= 80) break;
            }
            if (allItems.size() >= 80) break;
        }
    } else if (activeTab == TabCategory::Templates) {
        allItems.push_back({ i18n::tr("Electric Guitar (6-String Standard E)", "Elektro Gitar (6 Telli Standard E)"), "E A D G B e", "TPL", {}, 1, -1 });
        allItems.push_back({ i18n::tr("Rock / Metal Guitar (Drop D)", "Rock / Metal Gitar (Drop D)"), "D A D G B e", "TPL", {}, 2, -1 });
        allItems.push_back({ i18n::tr("7-String Metal Guitar (Standard B)", "7 Telli Metal Gitar (Standard B)"), "B E A D G B e", "TPL", {}, 3, -1 });
        allItems.push_back({ i18n::tr("8-String Extended Range (F#)", "8 Telli Gitar (Standard F#)"), "F# B E A D G B e", "TPL", {}, 4, -1 });
        allItems.push_back({ i18n::tr("4-String Bass Guitar", "4 Telli Bas Gitar"), "E A D G", "TPL", {}, 5, -1 });
        allItems.push_back({ i18n::tr("Turkish Oud (6-Course Fretless)", "Türk Udu (6 Sıra Tel Perdesiz)"), "C# F# B E A D", "OUD", {}, 9, -1 });
        allItems.push_back({ i18n::tr("Arabic Oud (6-Course Fretless)", "Arap Udu (6 Sıra Tel Perdesiz)"), "C F A D G C", "OUD", {}, 10, -1 });
        allItems.push_back({ i18n::tr("Drums / Percussion (GM Kit Ch 10)", "Davul / Perküsyon (GM Kit Ch 10)"), "GM Drum Map", "DRM", {}, 6, -1 });
        allItems.push_back({ i18n::tr("Rock Band (Guitar + Bass + Drums)", "Rock Grubu (Gitar + Bas + Davul)"), "3 Tracks", "TPL", {}, 7, -1 });
        allItems.push_back({ i18n::tr("Metal Band (Lead + Rhythm + Bass + Drums)", "Metal Grubu (Lead + Ritim + Bas + Davul)"), "4 Tracks", "TPL", {}, 8, -1 });
    } else if (activeTab == TabCategory::Import) {
        allItems.push_back({ i18n::tr("Import Guitar Pro File (.gp3 / .gp4 / .gp5 / .gp)...", "Guitar Pro Dosyası İçe Aktar (.gp3 / .gp4 / .gp5 / .gp)..."), "Guitar Pro", "GP", {}, -1, 1 });
        allItems.push_back({ i18n::tr("Import Standard MIDI File (.mid)...", "Standart MIDI Dosyası İçe Aktar (.mid)..."), "MIDI", "MID", {}, -1, 2 });
        allItems.push_back({ i18n::tr("Import PDF / Image Sheet or Tab (.pdf / .png / .jpg)...", "PDF / Görsel Nota veya Tab İçe Aktar (.pdf / .png / .jpg)..."), "OMR / AI Vision", "PDF", {}, -1, 3 });
    }

    clearRecentBtn.setVisible(activeTab == TabCategory::RecentFiles);
    clearRecentBtn.setEnabled(!AppSettings::instance().getRecentFiles().isEmpty());

    rebuildVisibleItems();
}

void WelcomeScreenComponent::rebuildVisibleItems() {
    filteredItems.clear();
    auto q = searchBox.getText().trim().toLowerCase();
    for (const auto& item : allItems) {
        if (q.isEmpty()
            || item.title.toLowerCase().contains(q)
            || item.subtitle.toLowerCase().contains(q)
            || item.badge.toLowerCase().contains(q)) {
            filteredItems.push_back(item);
        }
    }

    fileListBox.updateContent();
    if (!filteredItems.empty()) {
        fileListBox.selectRow(0, false, true);
        loadPreviewForRow(0);
    } else {
        previewSong.reset();
        previewTrackCombo.clear(juce::dontSendNotification);
        previewTrackCombo.setVisible(false);
        prevTrackBtn.setVisible(false);
        nextTrackBtn.setVisible(false);
        cornerOpenBtn.setVisible(false);
        centerPlayBtn.setVisible(false);
        previewHintText = (activeTab == TabCategory::RecentFiles)
            ? i18n::tr("No recent files yet.\nClick 'New File' or switch to 'TEMPLATES' to get started!",
                       "Henüz son açılan dosya yok.\nBaşlamak için 'Yeni Dosya'ya tıklayın veya 'ŞABLONLAR' sekmesine geçin!")
            : i18n::tr("No matching files found.", "Eşleşen dosya bulunamadı.");
    }
    repaint();
}

Song WelcomeScreenComponent::buildTemplateSong(int templateId) const {
    Song s;
    s.title = "Untitled Tab";
    s.artist = "";
    s.tempo = 120.0;
    switch (templateId) {
        case 2: s.tracks.push_back(Track::createDropDGuitar("Guitar Drop D")); break;
        case 3: s.tracks.push_back(Track::createGuitar7String("7-String Guitar")); break;
        case 4: s.tracks.push_back(Track::createGuitar8String("8-String Guitar")); break;
        case 5: s.tracks.push_back(Track::createBass4String("Bass Guitar")); break;
        case 9: s.tracks.push_back(Track::createTurkishOud("Turkish Oud")); break;
        case 10: s.tracks.push_back(Track::createArabicOud("Arabic Oud")); break;
        case 6: s.tracks.push_back(Track::createDrums("Drum Kit")); break;
        case 7:
            s.tracks.push_back(Track::createGuitar6String("Electric Guitar"));
            s.tracks.push_back(Track::createBass4String("Bass Guitar"));
            s.tracks.back().midiChannel = 2;
            s.tracks.push_back(Track::createDrums("Drum Kit"));
            break;
        case 8:
            s.tracks.push_back(Track::createDropDGuitar("Lead Guitar", juce::Colour(0xff5992ff)));
            s.tracks.push_back(Track::createDropDGuitar("Rhythm Guitar", juce::Colour(0xffe76f51)));
            s.tracks.back().midiChannel = 2;
            s.tracks.push_back(Track::createBass4String("Bass Guitar", juce::Colour(0xff2a9d8f)));
            s.tracks.back().midiChannel = 3;
            s.tracks.push_back(Track::createDrums("Drum Kit", juce::Colour(0xffe9c46a)));
            break;
        default:
            s.tracks.push_back(Track::createGuitar6String("Electric Guitar"));
            break;
    }
    for (int i = 0; i < 4; ++i)
        s.appendMeasure(4, 4);
    return s;
}

void WelcomeScreenComponent::loadPreviewForRow(int row) {
    previewSong.reset();
    previewTrackIndex = 0;
    previewHintText.clear();
    previewTrackCombo.clear(juce::dontSendNotification);

    if (row < 0 || row >= static_cast<int>(filteredItems.size())) {
        cornerOpenBtn.setVisible(false);
        centerPlayBtn.setVisible(false);
        previewTrackCombo.setVisible(false);
        prevTrackBtn.setVisible(false);
        nextTrackBtn.setVisible(false);
        repaint();
        return;
    }

    const auto& item = filteredItems[static_cast<size_t>(row)];

    if (item.templateId > 0) {
        previewSong = std::make_unique<Song>(buildTemplateSong(item.templateId));
        previewSong->title = item.title;
    } else if (item.file.existsAsFile()) {
        auto ext = item.file.getFileExtension().toLowerCase();
        Song loaded;
        juce::String err;
        bool ok = false;
        if (ext == ".tabio" || ext == ".notate")
            ok = Song::loadFromFile(item.file, loaded);
        else if (ext == ".gp3" || ext == ".gp4" || ext == ".gp5" || ext == ".gp" || ext == ".gpx")
            ok = GuitarProImporter::importFile(item.file, loaded, err);
        else if (ext == ".mid" || ext == ".midi")
            ok = MidiExporter::importMidiToSong(item.file, loaded, err);

        if (ok) {
            if (loaded.title.trim().isEmpty())
                loaded.title = item.file.getFileNameWithoutExtension();
            previewSong = std::make_unique<Song>(std::move(loaded));
        } else {
            previewHintText = i18n::tr("Click to open file:\n", "Dosyayı açmak için tıklayın:\n") + item.file.getFileName();
        }
    } else if (item.importActionId > 0) {
        previewHintText = item.title + "\n\n"
            + i18n::tr("Double-click or press the button to choose a file.",
                       "Dosya seçmek için çift tıklayın veya butona basın.");
    } else {
        previewHintText = i18n::tr("File no longer exists on disk:\n", "Dosya artık diskte bulunamıyor:\n") + item.file.getFileName();
    }

    bool hasSong = (previewSong != nullptr && !previewSong->tracks.empty());
    bool canOpen = (item.templateId > 0 || item.importActionId > 0 || item.file.existsAsFile());
    cornerOpenBtn.setVisible(canOpen);
    centerPlayBtn.setVisible(canOpen);
    previewTrackCombo.setVisible(hasSong);
    prevTrackBtn.setVisible(hasSong && previewSong->tracks.size() > 1);
    nextTrackBtn.setVisible(hasSong && previewSong->tracks.size() > 1);

    if (hasSong) {
        for (size_t i = 0; i < previewSong->tracks.size(); ++i) {
            previewTrackCombo.addItem(juce::String(static_cast<int>(i + 1)) + ". " + previewSong->tracks[i].name,
                                      static_cast<int>(i + 1));
        }
        previewTrackCombo.setSelectedId(1, juce::dontSendNotification);
    }

    repaint();
}

void WelcomeScreenComponent::openSelectedRow(int row) {
    if (row < 0 || row >= static_cast<int>(filteredItems.size()))
        return;

    const auto& item = filteredItems[static_cast<size_t>(row)];
    if (item.file.existsAsFile()) {
        if (onOpenSpecificFile) onOpenSpecificFile(item.file);
    } else if (item.templateId > 0) {
        if (onOpenTemplateSong) onOpenTemplateSong(buildTemplateSong(item.templateId));
    } else if (item.importActionId == 1) {
        if (onImportGuitarPro) onImportGuitarPro();
    } else if (item.importActionId == 2) {
        if (onImportMidi) onImportMidi();
    } else if (item.importActionId == 3) {
        if (onImportPdfImage) onImportPdfImage();
    }
}

int WelcomeScreenComponent::getNumRows() {
    return static_cast<int>(filteredItems.size());
}

void WelcomeScreenComponent::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) {
    if (row < 0 || row >= static_cast<int>(filteredItems.size()))
        return;
    const auto& item = filteredItems[static_cast<size_t>(row)];

    if (selected) {
        g.setColour(theme::accentBlue);
        g.fillRoundedRectangle(4.0f, 2.0f, static_cast<float>(width - 8), static_cast<float>(height - 4), 4.0f);
    } else {
        g.fillAll(juce::Colour(0xff15171d));
    }

    // Compact GP8-style file badge icon
    juce::Rectangle<float> iconRect(14.0f, (static_cast<float>(height) - 18.0f) * 0.5f, 24.0f, 18.0f);
    g.setColour(selected ? juce::Colours::white.withAlpha(0.24f) : theme::bgElevated);
    g.fillRoundedRectangle(iconRect, 3.0f);
    g.setColour(selected ? juce::Colours::white : theme::accentBlue.brighter(0.2f));
    g.setFont(juce::Font(9.5f, juce::Font::bold));
    g.drawText(item.badge, iconRect.toNearestInt(), juce::Justification::centred);

    // Title
    g.setColour(selected ? juce::Colours::white : theme::textPrimary);
    g.setFont(juce::Font(14.0f, selected ? juce::Font::bold : juce::Font::plain));
    g.drawText(item.title, 46, 0, width - 170, height, juce::Justification::centredLeft, true);

    // Right-aligned folder / tuning subtitle
    if (item.subtitle.isNotEmpty()) {
        g.setColour(selected ? juce::Colours::white.withAlpha(0.82f) : theme::textSecondary.withAlpha(0.70f));
        g.setFont(juce::Font(12.0f));
        g.drawText(item.subtitle, width - 160, 0, 148, height, juce::Justification::centredRight, true);
    }
}

void WelcomeScreenComponent::listBoxItemClicked(int row, const juce::MouseEvent&) {
    loadPreviewForRow(row);
}

void WelcomeScreenComponent::listBoxItemDoubleClicked(int row, const juce::MouseEvent&) {
    openSelectedRow(row);
}

void WelcomeScreenComponent::selectedRowsChanged(int lastRowSelected) {
    if (lastRowSelected >= 0 && lastRowSelected < static_cast<int>(filteredItems.size()))
        loadPreviewForRow(lastRowSelected);
}

void WelcomeScreenComponent::returnKeyPressed(int lastRowSelected) {
    openSelectedRow(lastRowSelected);
}

void WelcomeScreenComponent::paintSheetPreview(juce::Graphics& g, juce::Rectangle<float> sheetRect) const {
    // Crisp white paper page with subtle drop shadow (exact GP8 Welcome preview aesthetic)
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.fillRoundedRectangle(sheetRect.translated(2.0f, 3.0f), 2.5f);
    g.setColour(theme::sheetPaper);
    g.fillRoundedRectangle(sheetRect, 2.5f);

    if (!previewSong || previewSong->tracks.empty()) {
        g.setColour(theme::sheetInk.withAlpha(0.62f));
        g.setFont(juce::Font(13.5f));
        g.drawFittedText(previewHintText, sheetRect.reduced(22.0f).toNearestInt(),
                         juce::Justification::centred, 4);
        return;
    }

    int tIdx = std::clamp(previewTrackIndex, 0, static_cast<int>(previewSong->tracks.size()) - 1);
    const auto& tr = previewSong->tracks[static_cast<size_t>(tIdx)];

    auto inner = sheetRect.reduced(16.0f, 14.0f);

    // Mini header: song title + tempo
    g.setColour(theme::sheetInk);
    g.setFont(juce::Font(12.5f, juce::Font::bold));
    g.drawText(previewSong->title.isNotEmpty() ? previewSong->title : "Untitled Tab",
               inner.removeFromTop(16.0f).toNearestInt(), juce::Justification::centred, true);

    g.setColour(theme::sheetInk.withAlpha(0.68f));
    g.setFont(juce::Font(9.0f));
    juce::String sub = "Tempo: " + juce::String(static_cast<int>(std::round(previewSong->tempo))) + " BPM  |  " + tr.name;
    g.drawText(sub, inner.removeFromTop(13.0f).toNearestInt(), juce::Justification::centredLeft, true);
    inner.removeFromTop(6.0f);

    // Render up to 3 miniature notation + TAB systems
    int numStr = std::clamp(tr.getStringCount(), 4, 8);
    int totalMeasures = static_cast<int>(tr.measures.size());
    int measuresPerRow = 3;
    float staffSp = 4.2f;
    float tabSp = 5.4f;
    float staffH = staffSp * 4.0f;
    float tabH = tabSp * static_cast<float>(numStr - 1);
    float sysGap = 18.0f;

    int mCursor = 0;
    for (int sys = 0; sys < 3 && mCursor < totalMeasures; ++sys) {
        float yTop = inner.getY() + static_cast<float>(sys) * (staffH + 10.0f + tabH + sysGap);
        if (yTop + staffH + 10.0f + tabH > sheetRect.getBottom() - 12.0f)
            break;

        int rowCount = std::min(measuresPerRow, totalMeasures - mCursor);
        float leftX = inner.getX();
        float rowW = inner.getWidth();
        float clefW = 14.0f;
        float measW = (rowW - clefW) / static_cast<float>(measuresPerRow);
        float rowEndX = leftX + clefW + measW * static_cast<float>(rowCount);

        float tabTopY = yTop + staffH + 10.0f;

        // Left brace
        g.setColour(theme::sheetInk);
        g.drawLine(leftX, yTop, leftX, tabTopY + tabH, 1.3f);

        // 5 standard staff lines
        g.setColour(theme::sheetStaffLine.withAlpha(0.8f));
        for (int l = 0; l < 5; ++l)
            g.drawLine(leftX, yTop + l * staffSp, rowEndX, yTop + l * staffSp, 0.7f);

        // TAB string lines
        for (int s = 0; s < numStr; ++s)
            g.drawLine(leftX, tabTopY + s * tabSp, rowEndX, tabTopY + s * tabSp, 0.7f);

        // Mini TAB / Clef glyph
        g.setColour(theme::sheetInk.withAlpha(0.8f));
        g.setFont(juce::Font(7.0f, juce::Font::bold));
        g.drawText(tr.isPercussion ? "||" : (tr.clef == ClefType::Bass ? "F" : "G"),
                   static_cast<int>(leftX + 2), static_cast<int>(yTop), 11, static_cast<int>(staffH), juce::Justification::centred);
        g.drawText(tr.isPercussion ? "DRM" : "TAB",
                   static_cast<int>(leftX + 1), static_cast<int>(tabTopY), 13, static_cast<int>(tabH), juce::Justification::centred);

        // Measures & miniature notes
        for (int k = 0; k < rowCount; ++k) {
            const auto& meas = tr.measures[static_cast<size_t>(mCursor + k)];
            float mx = leftX + clefW + static_cast<float>(k) * measW;
            float mr = mx + measW;

            g.setColour(theme::sheetInk.withAlpha(0.75f));
            g.drawLine(mr, yTop, mr, tabTopY + tabH, 0.9f);

            int nb = static_cast<int>(meas.beats.size());
            if (nb <= 0) continue;
            float bw = (measW - 6.0f) / static_cast<float>(nb);
            for (int bi = 0; bi < nb; ++bi) {
                const auto& beat = meas.beats[static_cast<size_t>(bi)];
                if (beat.isRest || beat.notes.empty()) continue;
                float cx = mx + 3.0f + (static_cast<float>(bi) + 0.5f) * bw;

                float topNoteY = yTop + staffH * 0.5f;
                for (const auto& note : beat.notes) {
                    if (note.stringIndex < 0 || note.stringIndex >= numStr) continue;
                    // Miniature standard notehead
                    float nyStaff = yTop + staffH - std::clamp(static_cast<float>(note.fret % 12) * 0.25f + static_cast<float>(numStr - 1 - note.stringIndex) * 0.6f, 0.0f, 4.0f) * staffSp;
                    if (tr.isPercussion) {
                        if (const auto* dp = findDrumPieceByMidi(note.fret))
                            nyStaff = yTop + staffH - std::clamp(static_cast<float>(dp->staffRelStep) * 0.5f, 0.0f, 4.5f) * staffSp;
                    }
                    topNoteY = std::min(topNoteY, nyStaff);
                    g.setColour(theme::sheetInk);
                    g.fillEllipse(cx - 1.8f, nyStaff - 1.3f, 3.6f, 2.6f);

                    // Miniature TAB fret number
                    float nyTab = tabTopY + static_cast<float>(note.stringIndex) * tabSp;
                    g.setColour(theme::sheetPaper);
                    g.fillRect(cx - 4.0f, nyTab - 3.0f, 8.0f, 6.0f);
                    g.setColour(theme::sheetInk);
                    g.setFont(juce::Font(6.5f, juce::Font::bold));
                    g.drawText(juce::String(note.fret), static_cast<int>(cx - 5), static_cast<int>(nyTab - 3.5f),
                               10, 7, juce::Justification::centred);
                }

                // Miniature stem
                g.setColour(theme::sheetInk.withAlpha(0.75f));
                g.drawLine(cx + 1.6f, topNoteY, cx + 1.6f, topNoteY - 9.0f, 0.7f);
            }
        }
        mCursor += rowCount;
    }
}

void WelcomeScreenComponent::paint(juce::Graphics& g) {
    // Guitar Pro 8 Welcome Screen charcoal slate backdrop
    g.fillAll(juce::Colour(0xff232630));

    // Centered Hero Logo ("tab" white + ".io" cobalt blue #5992FF — exact GP8 typography proportions!)
    float cx = static_cast<float>(getWidth()) * 0.5f;
    juce::Font lightLogoFont(38.0f, juce::Font::plain);
    juce::Font boldLogoFont(38.0f, juce::Font::bold);
    float wLeft = lightLogoFont.getStringWidthFloat("tab");
    float wRight = boldLogoFont.getStringWidthFloat(".io");
    float totalW = wLeft + wRight;
    float startX = cx - totalW * 0.5f;

    g.setFont(lightLogoFont);
    g.setColour(juce::Colours::white);
    g.drawText("tab", static_cast<int>(startX), 18, static_cast<int>(wLeft + 4), 46, juce::Justification::centredLeft);

    g.setFont(boldLogoFont);
    g.setColour(theme::accentBlue);
    g.drawText(".io", static_cast<int>(startX + wLeft), 18, static_cast<int>(wRight + 6), 46, juce::Justification::centredLeft);

    // Left dark rounded pane (File list)
    g.setColour(juce::Colour(0xff15171d));
    g.fillRoundedRectangle(leftPaneRect, 5.0f);
    g.setColour(theme::borderSubtle.withAlpha(0.55f));
    g.drawRoundedRectangle(leftPaneRect, 5.0f, 1.0f);

    // Right dark rounded pane (Live sheet preview)
    g.setColour(juce::Colour(0xff15171d));
    g.fillRoundedRectangle(rightPaneRect, 5.0f);
    g.setColour(theme::borderSubtle.withAlpha(0.55f));
    g.drawRoundedRectangle(rightPaneRect, 5.0f, 1.0f);

    // Render live white sheet preview inside right pane
    if (!sheetPreviewRect.isEmpty())
        paintSheetPreview(g, sheetPreviewRect);
}

void WelcomeScreenComponent::paintOverChildren(juce::Graphics& g) {
    // Draw magnifying glass ON TOP of opaque searchBox so it is crisp & visible
    auto sb = searchBox.getBounds().toFloat();
    if (!sb.isEmpty()) {
        float sx = sb.getX() + 13.0f;
        float sy = sb.getCentreY() - 1.0f;
        g.setColour(theme::textSecondary);
        g.drawEllipse(sx - 4.5f, sy - 4.5f, 9.0f, 9.0f, 1.4f);
        g.drawLine(sx + 3.0f, sy + 3.0f, sx + 6.5f, sy + 6.5f, 1.6f);
    }
}

void WelcomeScreenComponent::resized() {
    int w = getWidth();
    int h = getHeight();
    int cx = w / 2;

    // Quick Action Links centered under logo
    int actionW = 220;
    newFileBtn.setBounds(cx - actionW / 2, 76, actionW, 28);
    openFileBtn.setBounds(cx - actionW / 2, 108, actionW, 28);

    // Centered Search Bar
    int searchW = std::min(310, std::max(220, w / 4));
    searchBox.setBounds(cx - searchW / 2, 148, searchW, 28);

    // Centered Category Tabs Row
    int tabY = 190;
    int tabH = 30;
    int contentW = std::min(1260, std::max(720, w - 160));
    int contentX = (w - contentW) / 2;
    int tabW = contentW / 4;
    recentTabBtn.setBounds(contentX + tabW * 0, tabY, tabW, tabH);
    localTabBtn.setBounds(contentX + tabW * 1, tabY, tabW, tabH);
    templatesTabBtn.setBounds(contentX + tabW * 2, tabY, tabW, tabH);
    importTabBtn.setBounds(contentX + tabW * 3, tabY, tabW, tabH);

    // Split two-column body below tabs
    int bodyTop = tabY + tabH + 8;
    int bottomMargin = 46;
    int bodyH = std::max(220, h - bodyTop - bottomMargin);
    int gap = 14;
    int paneW = (contentW - gap) / 2;

    leftPaneRect  = juce::Rectangle<float>(static_cast<float>(contentX), static_cast<float>(bodyTop),
                                           static_cast<float>(paneW), static_cast<float>(bodyH));
    rightPaneRect = juce::Rectangle<float>(static_cast<float>(contentX + paneW + gap), static_cast<float>(bodyTop),
                                           static_cast<float>(paneW), static_cast<float>(bodyH));

    fileListBox.setBounds(leftPaneRect.reduced(6.0f).toNearestInt());

    // Bottom-left "Clear Recent Files" button right below left pane
    clearRecentBtn.setBounds(contentX, bodyTop + bodyH + 10, 152, 26);

    // Right pane controls: top-right open icon, centered white portrait sheet, bottom track switcher
    cornerOpenBtn.setBounds(static_cast<int>(rightPaneRect.getRight()) - 34,
                            static_cast<int>(rightPaneRect.getY()) + 8, 26, 26);

    int trackBarH = 26;
    int trackBarY = static_cast<int>(rightPaneRect.getBottom()) - trackBarH - 8;
    int trackBarW = std::min(280, paneW - 32);
    int trackBarX = static_cast<int>(rightPaneRect.getCentreX()) - trackBarW / 2;

    prevTrackBtn.setBounds(trackBarX, trackBarY, 26, trackBarH);
    nextTrackBtn.setBounds(trackBarX + trackBarW - 26, trackBarY, 26, trackBarH);
    previewTrackCombo.setBounds(trackBarX + 30, trackBarY, trackBarW - 60, trackBarH);

    // Portrait sheet page centered inside right pane above track switcher
    float maxSheetH = static_cast<float>(trackBarY - bodyTop - 16);
    float sheetH = std::max(140.0f, maxSheetH);
    float sheetW = std::min(static_cast<float>(paneW - 84), sheetH * 0.72f);
    sheetPreviewRect = juce::Rectangle<float>(
        rightPaneRect.getCentreX() - sheetW * 0.5f,
        static_cast<float>(bodyTop + 8) + (maxSheetH - sheetH) * 0.5f,
        sheetW, sheetH);

    // Centered GP8-style Play/Open pill over the preview sheet
    centerPlayBtn.setBounds(static_cast<int>(sheetPreviewRect.getCentreX()) - 28,
                            static_cast<int>(sheetPreviewRect.getCentreY()) - 18,
                            56, 36);
}

} // namespace notate
